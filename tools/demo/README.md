# Demo en ligne BassManiacs

Page de demonstration partageable : un visiteur dépose un fichier audio
(ou une IR optionnelle), choisit un preset et règle les potards — le
serveur traite le fichier **hors-ligne** avec le vrai moteur du plugin
(`bassmaniacs-render`) et renvoie le `.wav` traité à écouter/télécharger.
La page propose aussi les téléchargements du standalone Linux et du VST3.

Aucune latence de jeu en direct n'est en jeu ici : c'est du rendu de
fichier, pas du temps réel. Pour jouer en direct, utiliser le
standalone (Linux/Windows/macOS via le workflow GitHub Actions).

## Lancer en local

Prérequis : le build Projucer à jour (`BassManiacs.a`), Python 3,
et `ffmpeg` pour les dépôts MP3/M4A/OGG (le moteur lit directement
WAV/AIFF/FLAC ; le serveur transcode le reste en WAV avant rendu).

```bash
./build-renderer.sh     # construit bassmaniacs-render (moteur de rendu)
python3 server.py       # puis http://127.0.0.1:8000/
```

Options du serveur : `--host` (défaut 127.0.0.1), `--port` (défaut 8000).
Les téléchargements servent `dist/*.tar.xz` (`tools/package-linux.sh`)
et le bundle VST3 du build local.

## Moteur de rendu (CLI)

```bash
./bassmaniacs-render --list-presets
./bassmaniacs-render --input in.wav --output out.wav --preset 3 \
    [--gain 2.0 --bass 0.55 --mid 0.5 --treble 0.5 --volume 1.0 --irgain 0 \
     --drive 1 --amp-lowman 0 --pad 0 --limiter 1 --ir cabinet.wav]
```

Les valeurs sont les unités brutes de l'APVTS (gain 0..10, tons 0..1,
volume 0..1, irgain en dB, booléens 0/1 ; `--amp-lowman` 1 = modèle
Tweed/Lowman, 0 = Stack).

## Écoute live (item 32)

Le bouton **▶ Écoute live** de la page démarre un flux de rendu continu :
le serveur traite le fichier en temps réel (moteur en mode `--stream`,
trames de réglages sur stdin) et l'envoie au navigateur, qui le joue via
un AudioWorklet alimenté en PCM. Tourner un potard ou changer de preset
pendant l'écoute pousse les nouveaux réglages en direct (débounce
200 ms côté client) — le moteur les applique au bloc suivant avec ses
lissages anti-clic habituels.

Latence perçue : pipeline volontairement court (buffers de quelques
dizaines de ms, item 33) — les réglages s'entendent quasi
instantanément en local, hors latence de sortie de l'appareil audio
(signalee sur la page), davantage via Internet (gigue réseau).
C'est une pré-écoute de
réglages sur fichier, **pas** un mode jeu en direct (pour jouer, prendre
le standalone). Pause/reprise : la position jouée est mémorisée et le
flux repart à cet endroit (pré-roll interne de 0,25 s pour chauffer les
états du plugin, la sortie démarre exactement à la position demandée).

Endpoints associés :
- `POST /api/live/start` `{audio, ir, settings, offsetSec}` → `{id, sampleRate, totalSamples, startSec}`
- `GET  /api/live-stream?id=…` → PCM float32 stéréo entrelacé, cadencé temps réel
- `POST /api/live/settings` `{id, settings}` → réglages poussés en direct
- `POST /api/live/stop` `{id}` → fin de session (nettoyage inclus)

## Hébergement gratuit — options

- **GitHub Pages (gratuit)** : la page est dans `docs/index.html` (avec
  `docs/demo-loop.mp3`, boucle de 20 s préchargée par défaut sur la page).
  Dans le dépôt GitHub : *Settings → Pages → Deploy from a branch →
  `master` / `docs`*. La vitrine et les téléchargements fonctionnent,
  mais le rendu/live exigent ce serveur Python : exposer ce serveur
  (ci-dessous) et ouvrir la page Pages avec `?api=https://<url-du-serveur>`
  une fois — l'adresse est mémorisée (localStorage) et tous les appels
  API/download l'utilisent.
- **Serveur de démo à la maison (gratuit)** : laisser tourner
  `server.py` et l'exposer en HTTPS via un tunnel (ex. Cloudflare
  Tunnel) — aucune ouverture de port, URL publique quand la machine
  est allumée. L'onglet Actions/le dépôt public héberge le code.
- **Petite VM gratuite** (ex. Oracle Cloud Free Tier) : déployer tel
  quel (Python + ffmpeg + binaire de rendu compilé sur la VM).

## Hébergement public — points d'attention

- Le serveur n'a **ni authentification ni TLS** : l'héberger derrière
  un reverse-proxy HTTPS, ou l'accepter sur un réseau de confiance.
- Limites intégrées : 32 Mo par fichier, 2 rendus simultanés,
  dossiers temporaires supprimés après chaque rendu.
- Les fichiers audio/IR déposés sont traités puis **effacés**
  (TemporaryDirectory) — aucun stockage.
- Les boutons Windows/macOS de la page pointent vers les Releases
  GitHub : renseigner `REPO_URL` en tête du `<script>` dans
  `index.html` une fois le workflow CI publié (voir
  `.github/workflows/build.yml`).
- Les IR tierces partagées par les visiteurs restent leur
  responsabilité de licence ; la démo n'en embarque aucune.
