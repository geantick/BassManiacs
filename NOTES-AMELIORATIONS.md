# BassManiacs-v2 — copie de travail

Copie réalisée le 12/12/2026 depuis :
`/home/tom/Documents/juce-projets/BassManiacs/BassManiacs/`

L'original n'a pas été modifié. Cette copie aplatit l'ancien double
dossier imbriqué (`BassManiacs/BassManiacs/`) : le projet est
directement à la racine de `BassManiacs-v2/`.

## Ce qui a été copié (23 Mo au lieu de 3,6 Go)

- `BassManiacs.jucer`, `Source/` (PluginProcessor/Editor + images), `JuceLibraryCode/`
- Exporters : `Builds/LinuxMakefile/` (sans `build/`), `Builds/VisualStudio2026/` (sans `x64/` ni `.vs/`), `Builds/MacOSX/`

Vérifié après copie : `Source/`, le `.jucer` et `JuceHeader.h` sont
identiques à l'original (`diff -r` sans écart).

## État de la compilation (12/12/2026)

`make CONFIG=Debug` dans `Builds/LinuxMakefile/` échoue sur le
header système manquant `X11/extensions/Xrandr.h`
(paquet `libxrandr-dev` absent sur cette machine).
Les chemins relatifs de la copie fonctionnent. Avant de recompiler :
installer les dépendances JUCE Linux (dont `libxrandr-dev`,
`libxinerama-dev`, `libxcursor-dev`).

Le `.jucer` déclare encore un chemin de modules Linux obsolète
(`../../juce`) alors que le Makefile utilise
`/home/tom/soft/JUCE/modules` : à corriger via Projucer quand on
ajoutera des fichiers au projet.

## Le plugin actuel (v1.0.0, Geantick)

Chaîne audio : Gain → saturation `tanh` asymétrique (mode Drive) ou
limiteur doux (mode Clean) → tone stack 3 filtres IIR (Bass 180 Hz /
Mid 600 Hz / Treble 3,5 kHz, ±12 dB) → convolution IR de cabinet
(`.wav`, navigation précédent/suivant) → Volume.
GUI : 5 knobs bakélite, bouton Drive, 2 skins (Classic / Luxury).

## Pistes d'amélioration repérées à la lecture du code

1. **Oversampling jamais utilisé** : `oversampling` est créé et
   préparé dans `prepareToPlay`, mais `processBlock` sature
   directement au taux d'échantillonnage d'origine → répliement
   spectral (aliasing) sur la distorsion. Brancher la saturation
   dans l'oversampling 2×/4×.
2. **Sauvegarde de l'IR absente** : `getStateInformation` ne stocke
   que les paramètres APVTS ; l'IR chargée n'est pas rechargée
   quand on rouvre la session DAW. Stocker le chemin dans l'état.
3. **Mono→stéréo forcé** : dès que le buffer a ≥ 2 canaux, le canal
   droit est écrasé par le gauche — une vraie entrée stéréo perd
   sa spatialisation. Ne dupliquer que depuis un bus mono.
4. **`updateToneStack()` à chaque bloc** : recalcule les
   coefficients IIR en permanence (allocations). Ne recalculer que
   si Bass/Mid/Treble changent, idéalement avec lissage.
5. **Échelles de paramètres** : Gain linéaire 0–10, tone stack en
   0–1 mappé sur ±12 dB, Volume par défaut 0,5 (divise le niveau
   par 2). Passer en dB/log + unités affichées dans les knobs.
6. **UI** : texte des sliders noir même en skin Luxury, bouton
   Drive invisible (`setAlpha(0)`) dont la zone de clic doit rester
   synchro avec le dessin custom dans `paint()`.
7. **Navigation IR** : la liste ne cherche que `*.wav` alors que le
   sélecteur accepte aussi `.aif` ; `currentIRName`/`irFiles` sont
   accédés depuis l'éditeur et le processeur sans protection
   pendant que l'audio tourne.
8. **Mode Clean** : `tanh(x*0.5)` colore toujours le son ; un vrai
   bypass ou un seuil serait plus transparent.

## Prochaine étape

Choisir la première amélioration à appliquer ensemble
(son/DSP en priorité ?), puis recompiler et tester dans REAPER.
