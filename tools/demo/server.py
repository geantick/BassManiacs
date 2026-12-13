#!/usr/bin/env python3
"""Serveur de demo BassManiacs (page + rendu hors-ligne), bibliotheque stdlib uniquement.

    ./build-renderer.sh && python3 server.py          # http://127.0.0.1:8000

Endpoints :
    GET  /                page de demo (index.html)
    GET  /icon.png        icone du paquet (ou l'artwork d'origine)
    GET  /api/presets     presets d'usine (JSON genere par le moteur de rendu)
    POST /api/render      JSON {audio:{filename,base64}, ir:{filename,base64}|null,
                                settings:{preset,gain,bass,...}} -> wav traite (binaire)
    GET  /download/linux  archive standalone Linux (dist/*.tar.xz)
    GET  /download/vst3-linux  bundle VST3 Linux (.tar.xz genere a la volee)

Attention : aucun fichier n'est conserve (dossiers temporaires supprimes
apres rendu), mais le serveur n'a ni authentification ni TLS — reserve a
un usage local ou derriere un reverse-proxy de confiance.
"""
import argparse
import base64
import fcntl
import glob
import io
import json
import os
import queue
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

DEMO_DIR = Path(__file__).resolve().parent
ROOT = DEMO_DIR.parent.parent
RENDERER = DEMO_DIR / "bassmaniacs-render"
INDEX = ROOT / "docs" / "index.html"  # page unique, servie aussi par GitHub Pages (dossier docs/)
MAX_AUDIO_BYTES = 32 * 1024 * 1024
ALLOWED_EXTS = {".wav", ".aif", ".aiff", ".flac"}

# Parametres acceptes depuis la page -> flags du moteur de rendu
SETTING_FLAGS = {
    "gain": "--gain", "bass": "--bass", "mid": "--mid", "treble": "--treble",
    "volume": "--volume", "irgain": "--irgain", "drive": "--drive",
    "ampLowman": "--amp-lowman", "pad": "--pad", "limiter": "--limiter",
    "ultraLo": "--ultra-lo", "ultraHi": "--ultra-hi", "presence": "--presence",
    "bright": "--bright", "midFreq": "--mid-freq", "preset": "--preset",
}

render_semaphore = threading.Semaphore(2)
_presets_cache = None
_presets_lock = threading.Lock()

# ------------------------------------------------------------ sessions live
# Une session = un processus bassmaniacs-render --stream qui lit le fichier
# audio et ecrit le PCM traite (float32 stereo entrelace) sur stdout ; les
# reglages arrivent en trames 'P' sur son stdin, sans interrompre le flux.
_live_sessions = {}
_live_lock = threading.Lock()


class LiveSession:
    def __init__(self, cmd):
        self.proc = subprocess.Popen(cmd, stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        # Pipe stdout du moteur reduit a 8 Ko (~21 ms d'audio) : sinon le
        # moteur peut avoir ~170 ms d'avance non consommee (item 33).
        try:
            fcntl.fcntl(self.proc.stdout.fileno(), 1031, 8192)  # F_SETPIPE_SZ
        except OSError:
            pass
        self.write_lock = threading.Lock()
        # File courte mais pas trop (item 34bis) : elle absorbe la gigue
        # du moteur sans ajouter de latence (le cadencement borne l'avance
        # renvoyee au client, pas la profondeur de file).
        self.out_queue = queue.Queue(maxsize=16)
        self.tmpdir = None
        header = self.proc.stderr.readline()
        try:
            meta = json.loads(header)
        except Exception:
            detail = header.decode(errors="replace").strip() or "demarrage impossible"
            raise RuntimeError(f"moteur de rendu : {detail}")
        self.sample_rate = int(meta["sr"])
        self.total_samples = int(meta["samples"])
        self.start_sample = int(meta.get("start", 0))
        self._pump_thread = threading.Thread(target=self._pump, daemon=True)
        self._pump_thread.start()

    def _pump(self):
        try:
            while True:
                data = os.read(self.proc.stdout.fileno(), 8192)
                if not data:
                    break
                self.out_queue.put(data)
        except (OSError, ValueError):
            pass
        self.out_queue.put(None)  # fin de flux

    def send_settings(self, settings):
        payload = json.dumps(settings).encode()
        frame = b"P" + struct.pack("<I", len(payload)) + payload
        with self.write_lock:
            if self.proc.poll() is None:
                self.proc.stdin.write(frame)
                self.proc.stdin.flush()

    def stop(self):
        try:
            with self.write_lock:
                if self.proc.poll() is None:
                    self.proc.stdin.write(b"Q")
                    self.proc.stdin.flush()
        except (BrokenPipeError, OSError):
            pass
        try:
            self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.proc.kill()


def write_upload(data: bytes, filename: str, directory: Path, stem: str) -> Path:
    """Ecrit l'upload dans le dossier temporaire ; transcode via ffmpeg si le
    format n'est pas lu directement par le moteur (wav/aif/aiff/flac) —
    couvre mp3, m4a, ogg… (cas reel : fichier mp3 depose sur la page)."""
    ext = Path(filename or "").suffix.lower()
    src = directory / f"{stem}{ext or '.bin'}"
    src.write_bytes(data)
    if ext in {".wav", ".aif", ".aiff", ".flac"}:
        return src
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg is None:
        raise ValueError(f"format {ext or 'inconnu'} non pris en charge (convertir en WAV ; ffmpeg absent du serveur)")
    out = directory / f"{stem}.wav"
    done = subprocess.run([ffmpeg, "-y", "-v", "error", "-i", str(src), str(out)],
                          capture_output=True, text=True, timeout=180)
    if done.returncode != 0 or not out.exists():
        raise ValueError(f"format audio non pris en charge : {filename}")
    return out


def load_presets():
    global _presets_cache
    with _presets_lock:
        if _presets_cache is None:
            out = subprocess.run([str(RENDERER), "--list-presets"],
                                 capture_output=True, text=True, timeout=60, check=True)
            _presets_cache = out.stdout.strip()
        return _presets_cache


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):  # journal discret sur stderr
        sys.stderr.write("[demo] %s - %s\n" % (self.address_string(), fmt % args))

    def send_bytes(self, data, ctype, code=200, headers=None):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(data)

    def send_json(self, obj, code=200):
        self.send_bytes(json.dumps(obj).encode(), "application/json", code)

    # ------------------------------------------------------------- live API
    def handleLiveStream(self, query):
        session_id = (query.get("id") or [""])[0]
        with _live_lock:
            entry = _live_sessions.get(session_id)
        if entry is None:
            self.send_json({"error": "session live inconnue"}, 404)
            return
        session = entry["session"]
        # Flux HTTP/1.0 deconnecte-delimite : ferme par la fin du handler.
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        sr = session.sample_rate
        initial_allowance = int(0.09 * sr)  # marge anti-dropout (item 34bis) : tweaks en ~0,2 s, sans coupures
        sent_frames = 0
        started = time.monotonic()
        try:
            while True:
                try:
                    chunk = session.out_queue.get(timeout=15)
                except queue.Empty:
                    break
                if chunk is None:
                    break
                # Cadencement temps reel (petite avance initiale pour la gigue)
                while True:
                    elapsed = time.monotonic() - started
                    ahead = sent_frames - initial_allowance - elapsed * sr
                    if ahead <= 0:
                        break
                    time.sleep(min(0.01, ahead / sr))
                self.wfile.write(chunk)
                self.wfile.flush()
                sent_frames += len(chunk) // 8
        except (BrokenPipeError, ConnectionResetError, OSError):
            pass  # client parti (pause) : on arrete la session
        finally:
            self.stopLiveSession(session_id)

    def stopLiveSession(self, session_id):
        with _live_lock:
            entry = _live_sessions.pop(session_id, None)
        if entry is not None:
            entry["session"].stop()
            if entry.get("tmpdir") is not None:
                entry["tmpdir"].cleanup()

    def handleLivePost(self, path, payload):
        try:
            if path == "/api/live/start":
                audio = payload.get("audio") or {}
                audio_bytes = base64.b64decode(audio.get("base64", ""), validate=True)
                if not audio_bytes or len(audio_bytes) > MAX_AUDIO_BYTES:
                    self.send_json({"error": "fichier audio invalide ou trop volumineux"}, 400)
                    return
                settings = payload.get("settings") or {}
                tmpdir = tempfile.TemporaryDirectory(prefix="bassmaniacs-live-")
                in_path = write_upload(audio_bytes, audio.get("filename", ""), Path(tmpdir.name), "input")
                cmd = [str(RENDERER), "--stream", "--input", str(in_path)]
                for key, flag in SETTING_FLAGS.items():
                    if key in settings and settings[key] is not None:
                        cmd += [flag, repr(float(settings[key]))]
                if payload.get("ir"):
                    ir_bytes = base64.b64decode(payload["ir"].get("base64", ""), validate=True)
                    if not ir_bytes or len(ir_bytes) > MAX_AUDIO_BYTES:
                        tmpdir.cleanup()
                        self.send_json({"error": "IR invalide ou trop volumineuse"}, 400)
                        return
                    ir_path = write_upload(ir_bytes, payload["ir"].get("filename", ""), Path(tmpdir.name), "ir")
                    cmd += ["--ir", str(ir_path)]
                offset_sec = float(payload.get("offsetSec") or 0.0)
                cmd += ["--start-sec", repr(offset_sec)]
                session = LiveSession(cmd)
                session.tmpdir = tmpdir
                session_id = uuid.uuid4().hex[:16]
                with _live_lock:
                    _live_sessions[session_id] = {"session": session, "tmpdir": tmpdir}
                self.send_json({"id": session_id, "sampleRate": session.sample_rate,
                                "totalSamples": session.total_samples,
                                "startSec": offset_sec})
            elif path == "/api/live/settings":
                with _live_lock:
                    entry = _live_sessions.get(payload.get("id", ""))
                if entry is None:
                    self.send_json({"error": "session live inconnue"}, 404)
                    return
                entry["session"].send_settings(payload.get("settings") or {})
                self.send_json({"ok": True})
            elif path == "/api/live/stop":
                self.stopLiveSession(payload.get("id", ""))
                self.send_json({"ok": True})
            else:
                self.send_json({"error": "introuvable"}, 404)
        except Exception as exc:  # noqa: BLE001
            self.send_json({"error": str(exc)}, 400)

    # ------------------------------------------------------------------ GET
    def do_GET(self):
        path = urlparse(self.path).path
        try:
            if path in ("/", "/index.html"):
                self.send_bytes(INDEX.read_bytes(), "text/html; charset=utf-8")
            elif path == "/demo-loop.mp3":
                loop_path = ROOT / "docs" / "demo-loop.mp3"
                if loop_path.exists():
                    self.send_bytes(loop_path.read_bytes(), "audio/mpeg")
                else:
                    self.send_json({"error": "boucle de demo absente"}, 404)
            elif path == "/icon.png":
                candidates = sorted(glob.glob(str(ROOT / "dist" / "*" / "share/icons/hicolor/256x256/apps/bassmaniacs.png")))
                icon = Path(candidates[0]) if candidates else ROOT / "Source" / "bassmaniacs.png"
                self.send_bytes(icon.read_bytes(), "image/png")
            elif path == "/api/presets":
                self.send_bytes(load_presets().encode(), "application/json")
            elif path == "/download/linux":
                archives = sorted(glob.glob(str(ROOT / "dist" / "BassManiacs-*-linux-x86_64.tar.xz")))
                if not archives:
                    self.send_json({"error": "archive Linux absente (lancer tools/package-linux.sh)"}, 404)
                else:
                    data = Path(archives[-1]).read_bytes()
                    self.send_bytes(data, "application/x-xz", headers={
                        "Content-Disposition": f'attachment; filename="{Path(archives[-1]).name}"'})
            elif path == "/api/live-stream":
                self.handleLiveStream(parse_qs(urlparse(self.path).query))
            elif path == "/download/vst3-linux":
                bundle = ROOT / "Builds/LinuxMakefile/build/BassManiacs.vst3"
                if not bundle.is_dir():
                    self.send_json({"error": "bundle VST3 absent (builder le projet d'abord)"}, 404)
                else:
                    buf = io.BytesIO()
                    with tarfile.open(fileobj=buf, mode="w:xz") as tf:
                        tf.add(bundle, arcname="BassManiacs.vst3")
                    self.send_bytes(buf.getvalue(), "application/x-xz", headers={
                        "Content-Disposition": 'attachment; filename="BassManiacs.vst3.tar.xz"'})
            else:
                self.send_json({"error": "introuvable"}, 404)
        except Exception as exc:  # noqa: BLE001 - reponse JSON systematique
            self.send_json({"error": str(exc)}, 500)

    # ----------------------------------------------------------------- POST
    def do_POST(self):
        path = urlparse(self.path).path
        if path.startswith("/api/live/"):
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > MAX_AUDIO_BYTES * 2:
                self.send_json({"error": "requete trop volumineuse"}, 413)
                return
            try:
                payload = json.loads(self.rfile.read(length))
            except Exception as exc:  # noqa: BLE001
                self.send_json({"error": f"JSON invalide : {exc}"}, 400)
                return
            self.handleLivePost(path, payload)
            return
        if path != "/api/render":
            self.send_json({"error": "introuvable"}, 404)
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > MAX_AUDIO_BYTES * 2:
                self.send_json({"error": "requete trop volumineuse"}, 413)
                return
            payload = json.loads(self.rfile.read(length))
            audio = payload.get("audio") or {}
            audio_bytes = base64.b64decode(audio.get("base64", ""), validate=True)
            if not audio_bytes or len(audio_bytes) > MAX_AUDIO_BYTES:
                self.send_json({"error": "fichier audio invalide ou trop volumineux"}, 400)
                return
            ir_bytes = None
            if payload.get("ir"):
                ir_bytes = base64.b64decode(payload["ir"].get("base64", ""), validate=True)
                if not ir_bytes or len(ir_bytes) > MAX_AUDIO_BYTES:
                    self.send_json({"error": "IR invalide ou trop volumineuse"}, 400)
                    return
            settings = payload.get("settings") or {}

            with tempfile.TemporaryDirectory(prefix="bassmaniacs-demo-") as td:
                in_path = write_upload(audio_bytes, audio.get("filename", ""), Path(td), "input")
                out_path = Path(td) / "output.wav"
                cmd = [str(RENDERER), "--input", str(in_path), "--output", str(out_path)]
                for key, flag in SETTING_FLAGS.items():
                    if key in settings and settings[key] is not None:
                        cmd += [flag, repr(float(settings[key]))]
                if ir_bytes:
                    ir_path = write_upload(ir_bytes, (payload.get("ir") or {}).get("filename", ""), Path(td), "ir")
                    cmd += ["--ir", str(ir_path)]

                with render_semaphore:
                    done = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
                if done.returncode != 0 or not out_path.exists():
                    detail = (done.stderr or done.stdout or "echec du rendu").strip()[-500:]
                    self.send_json({"error": f"rendu impossible : {detail}"}, 400)
                    return
                self.send_bytes(out_path.read_bytes(), "audio/wav")
        except Exception as exc:  # noqa: BLE001
            self.send_json({"error": str(exc)}, 500)


def main():
    parser = argparse.ArgumentParser(description="Serveur de demo BassManiacs")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8000)
    args = parser.parse_args()
    if not RENDERER.exists():
        sys.exit(f"Moteur de rendu introuvable : {RENDERER}\nConstruire d'abord : ./build-renderer.sh")
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    print(f"Demo BassManiacs sur http://{args.host}:{args.port}/ (Ctrl-C pour arreter)")
    if args.host != "127.0.0.1":
        print("ATTENTION : serveur expose sans authentification ni TLS.")
    server.serve_forever()


if __name__ == "__main__":
    main()
