# BassManiacs

[English version](README.en.md)

Préampli basse pour VST3 et standalone (Linux / Windows / macOS) :
deux modèles d'ampli recréés au banc d'essai — un **Stack moderne**
(type ampli à lampes moderne) et un **Tweed vintage** (réseau passif
FMV interactif modélisé en MNA trapézoïdal) — préampli multi-étages
avec sag d'alimentation, convolution d'impulses de cabinet
(compensation de niveau calibrée sur la réponse passe-bas de l'IR),
limiteur de sécurité lookahead, presets d'usine et utilisateur, et
7 habillages graphiques.

![Peau Luxury](docs/screenshot-luxury.png)

![Peau Cabinet](docs/screenshot-cabinet.png)

## Télécharger

Dernière release sur la page **Releases** du dépôt :
`BassManiacs-<version>-linux-x86_64.zip` / `-windows-x86_64.zip` /
`-macos-universal.zip` (standalone + VST3 dans chaque archive, sommes
SHA256 incluses).

- **Linux** : décompresser, `./install.sh` (utilisateur, sans sudo).
- **Windows** : copier le `.vst3` dans votre dossier VST3, ou lancer le `.exe`.
- **macOS** : non signé — premier lancement par « clic droit → Ouvrir ».

## Démo en ligne

Le dossier `docs/` contient la page de démonstration (hébergeable en
GitHub Pages) : dépôt d'un fichier audio, réglages en direct ou rendu
hors-ligne téléchargeable. Voir `tools/demo/README.md` pour lancer le
serveur de rendu en local.

## Compiler depuis les sources

Trois voies, selon votre plateforme :

```bash
# CMake (CI et builds locaux multiplateformes)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
# Linux : sudo apt install libasound2-dev libx11-dev libxext-dev \
#   libxrandr-dev libxinerama-dev libxcursor-dev libxrender-dev \
#   libfreetype6-dev libfontconfig1-dev libcurl4-openssl-dev libgtk-3-dev
# macOS universel : ajouter -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"

# Projucer (référence du projet, exporters Linux/Visual Studio/Xcode)
# Ouvrir BassManiacs.jucer avec Projucer 8.0.12 puis resave + build.
```

Le workflow `.github/workflows/build.yml` construit les trois OS à
chaque push et publie une Release à chaque tag `v*`.

## Notes de développement

`NOTES-AMELIORATIONS.md` retrace l'historique complet du projet
(décisions DSP, mesures au harnais, correctifs anti-clic, peaux).
