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

Prérequis : le build Projucer à jour (`BassManiacs.a`), Python 3.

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
