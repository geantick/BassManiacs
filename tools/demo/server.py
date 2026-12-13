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
import glob
import io
import json
import subprocess
import sys
import tarfile
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

DEMO_DIR = Path(__file__).resolve().parent
ROOT = DEMO_DIR.parent.parent
RENDERER = DEMO_DIR / "bassmaniacs-render"
INDEX = DEMO_DIR / "index.html"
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

    # ------------------------------------------------------------------ GET
    def do_GET(self):
        path = urlparse(self.path).path
        try:
            if path in ("/", "/index.html"):
                self.send_bytes(INDEX.read_bytes(), "text/html; charset=utf-8")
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
                in_path = Path(td) / "input.wav"
                in_path.write_bytes(audio_bytes)
                out_path = Path(td) / "output.wav"
                cmd = [str(RENDERER), "--input", str(in_path), "--output", str(out_path)]
                for key, flag in SETTING_FLAGS.items():
                    if key in settings and settings[key] is not None:
                        cmd += [flag, repr(float(settings[key]))]
                if ir_bytes:
                    ir_path = Path(td) / "ir.wav"
                    ir_path.write_bytes(ir_bytes)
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
