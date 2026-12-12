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

✅ **Build complet vérifié** : VST3 (18 Mo, Release) + Standalone
liés sans erreur dans `Builds/LinuxMakefile/build/`.

Cette machine n'a pas les headers de dev JUCE Linux
(`libxrandr-dev`, `libxinerama-dev`, `libxcursor-dev`,
`libxrender-dev`, `libxext-dev`, `libfreetype-dev`, GTK/WebKit).
Sans sudo, la compilation a été faite avec les `.deb` téléchargés
(`apt-get download`) et extraits dans `/tmp/opencode/juce-deps/root`,
plus `-DJUCE_WEB_BROWSER=0` (le navigateur web JUCE n'est pas
utilisé par ce plugin) :

```
make CONFIG=Release -j12 \
  CPPFLAGS="-DJUCE_WEB_BROWSER=0 -I/tmp/opencode/juce-deps/root/usr/include -I/tmp/opencode/juce-deps/root/usr/include/freetype2" \
  LDFLAGS="-L/tmp/opencode/juce-deps/root/usr/lib/x86_64-linux-gnu"
```

Alternative propre : installer les paquets ci-dessus
(+ `libgtk-3-dev libwebkit2gtk-4.1-dev`) avec sudo, puis
`make CONFIG=Release` sans les options ci-dessus.

⚠️ Le post-build du Makefile échoue silencieusement
(`cp: cannot overwrite non-directory '/home/tom/.vst3/BassManiacs.vst3'`) :
ce fichier est une DLL Windows (8 janv.) qui bloque la copie du
bundle Linux. Décider ensemble quoi en faire avant d'installer
la v2 dans `~/.vst3/`.

🚨 **Ne jamais installer pendant que REAPER tourne** (constaté
12/12 : 3 crashs SIGBUS à 20:19:31, 20:24:15, 20:25:21, chacun à la
seconde exacte d'un `make` de post-build). Le `cp -R` du Makefile
écrase le `.so` **en place** (même inode, tronqué puis réécrit) ;
REAPER a le fichier mappé en mémoire comme exécutable → pages
tronquées → `SIGBUS/BUS_ADRERR` dans le code du plugin.
Protocole : **fermer REAPER avant de compiler/installer**, ou
installer via un fichier temporaire + `mv` (renommage atomique,
l'ancien inode reste intact pour le processus en cours).
Commande de build sûre (copie auto désactivée via
`JUCE_VST3DESTDIR=`, installation ensuite par `mv` temporaire) —
validée le 12/12 avec REAPER ouvert, aucun crash.

Le `.jucer` déclare encore un chemin de modules Linux obsolète
(`../../juce`) alors que le Makefile utilise
`/home/tom/soft/JUCE/modules` : à corriger via Projucer quand on
ajoutera des fichiers au projet.

## Le plugin actuel (v1.0.0, Geantick)

Chaîne audio : Gain → saturation `tanh` asymétrique (mode Drive) ou
limiteur doux (mode Clean) → tone stack 3 filtres IIR (Bass 180 Hz /
Mid 600 Hz / Treble 3,5 kHz, ±12 dB) → convolution IR de cabinet
(`.wav`, navigation précédent/suivant) → Volume.
GUI : 6 knobs bakélite (dont IR LVL), bouton Drive, 2 skins (Classic / Luxury).

## Pistes d'amélioration repérées à la lecture du code

1. ✅ **Oversampling branché (12/12)** : il était en fait à ×1
   (`oversampling(2, 0, …)` = facteur 0 = étape factice dans JUCE 8).
   Passé en vrai ×4 (`(2, 2, …)`), saturation `tanh` traitée dans
   le bloc sur-échantillonné, `setLatencySamples` déclaré au DAW,
   gain lissé sur ~20 ms.
2. ✅ **Baisse de niveau IR corrigée + sauvegarde (12/12)** :
   JUCE normalise l'énergie de l'IR à 0,125/√Σh²
   (`calculateNormalisationFactor`), soit −18,06 dB RMS systématiques.
   Compensation fixe ×8 après convolution + paramètre **IR_GAIN**
   (−24…+24 dB, défaut 0 = niveau dry retrouvé, lissé ~20 ms).
   Le chemin de l'IR est stocké dans l'état (`currentIRFile`) et
   rechargé à la réouverture ; le sélecteur rouvre dans le dossier
   de l'IR courante (ex. `/run/media/tom/COMMUN/IR/`).
3. ✅ **Mono→stéréo corrigé (12/12)** : le canal droit n'est
   recopié depuis la gauche que s'il est entièrement silencieux
   sur le bloc. Une vraie entrée stéréo conserve sa spatialisation.
4. ✅ **`updateToneStack()` optimisé (12/12)** : coefficients
   recalculés uniquement si les valeurs lissées (~20 ms, anti-zipper)
   ont bougé au-delà de 1e-5, avec réinitialisation forcée au
   changement de sample rate.
5. ✅ **Affichage en dB (12/12)** : les textboxes des 6 knobs
   affichent des dB (Gain = entrée saturation, Bass/Mid/Treble =
   ±12 dB, Volume, IR LVL) avec conversion inverse pour la saisie
   clavier. Les plages internes des paramètres sont volontairement
   inchangées pour ne pas casser les sessions sauvegardées.
   ⚠️ Piège JUCE : `SliderParameterAttachment` écrase
   `textFromValueFunction`/`valueFromTextFunction` dans son
   constructeur. Déplacer nos lambdas après les attachments n'a
   pas suffi en pratique (screenshot REAPER : toujours brut).
   **Fix canonique JUCE 8** : texte défini dans les paramètres via
   `AudioParameterFloatAttributes().withStringFromValueFunction(...).withValueFromStringFunction(...)`
   — l'attachment délègue alors à `param.getText()` (et le DAW
   affiche aussi les dB). Vérifié par harnais headless instanciant
   le vrai processeur : Gain 7→`20.4 dB`, Bass `2.4 dB`, Mid
   `-1.2 dB`, Volume `-6.0 dB`, IR `3.0 dB` (tous OK). Les lambdas
   slider restent en place, cohérentes avec les paramètres.
   Corrigés au passage : boutons preset élargis, états
   LIMIT/DRIVE colorés, label d'IR élargi.
6. ✅ **UI peau Luxury + Drive visible (12/12)** : textboxes des
   knobs et labels en blanc sur fond semi-transparent en Luxury
   (noir en Classic), peau **persistée en session** (attribut
   `luxurySkin` de l'état). Le bouton DRIVE est maintenant un vrai
   `TextButton` basculant visible (surligné quand actif), le switch
   dessiné dans `paint()` est supprimé (LED + libellé conservés).
   **Fond refait (12/12)** : l'image IA d'origine dessinait de faux
   knobs/boutons impossibles à aligner — remplacée par un fond
   propre généré par `tools/make-background.py` (1200×700, cadre
   doré + toile sombre + logo, zéro faux contrôle), `BinaryData`
   régénéré dans la foulée (21 Ko au lieu de 2,3 Mo). Originale
   conservée dans `background-ai-original.png.bak`.
7. ✅ **Navigation IR étendue (12/12)** : `*.wav/*.aif/*.aiff/*.flac`
   dans la liste précédent/suivant (tri naturel) et dans le sélecteur.
   Reste mineur : `currentIRName`/`irFiles` sont accédés côté éditeur
   uniquement (thread message) ; l'audio ne lit que l'`atomic irIsLoaded`
   et le moteur de convolution interne thread-safe de JUCE.
8. ✅ **Mode Clean transparent (12/12)** : linéaire sous le genou
   0,8 (−2 dBFS), soft-knee `tanh` seulement au-dessus (C¹ continu),
   même gain petits signaux qu'avant. Sûr grâce au limiteur final.
9. ✅ **Limiteur de sécurité post-IR (12/12)** : après le Volume,
   plafond −1 dBFS, lookahead ~2 ms (anneau de retard, latence
   déclarée), détection liée stéréo, release ~100 ms adaptée basse.
   Rampe d'attaque atteignant la cible à la première violation
   (validée en simulation Python : pic contenu à −1,00 dB pour
   blocs 64→512 et divers offsets ; passthrough bit-exact quand
   aucun pic ne dépasse). Bouton **LIMIT** en haut de l'éditeur
   (défaut activé) pour comparer/bypass.
10. ✅ **Presets d'usine (12/12)** : 6 presets internes (Clean DI,
    Finger Classic, Pick Attack, Modern Drive, Sub Dub, Slap Scoop)
    via `< nom >` en haut à gauche de l'éditeur ; l'index du preset
    courant est sauvegardé en session (métadonnée d'affichage,
    "Custom" par défaut). L'API programs VST n'est pas utilisée.

11. ✅ **Boutons accordés à la peau Luxury (12/12)** : les
    `TextButton` gardaient le gris métallique par défaut (seul
    `updateSkinColours()` traitait textboxes/labels). `CustomKnob`
    (déjà le LookAndFeel des knobs) dessine maintenant aussi les
    boutons : en Classic, délégation pure à `LookAndFeel_V4`
    (rendu inchangé) ; en Luxury, dégradé sombre (61,51,37)→
    (36,30,23) = le panneau du fond, liseré doré (168,137,74),
    or vif (217,183,106) au survol/enfoncement/état ON, texte doré
    (blanc quand le bouton basculant est actif). Les couleurs ON
    DRIVE (orange) / LIMIT (sarcelle) servent de base au dégradé
    quand ils sont actifs. Le flag se bascule dans
    `updateSkinColours()` (+ `repaint()` des boutons), peau restaurée
    comme le reste. Vérifié par harnais JUCE offscreen
    (`createComponentSnapshot`, GUI initialisé sans fenêtre) :
    captures Luxury/Classic relues visuellement, build Release OK
    sans installation.

## Prochaine étape

Tester dans REAPER (redémarrer REAPER pour recharger le binaire
installé dans `~/.vst3/BassManiacs.vst3/`, l'installation atomique
cf. ci-dessus ne crash pas le processus en cours mais ne recharge
pas le nouveau code dans l'instance déjà ouverte) : basculer peau
STYLE (textes lisibles en Luxury, peau conservée après réouverture),
bouton DRIVE visible, IR `.aif/.flac` dans la navigation ‹ ›.
Pistes restantes : bump version 1.1.0 + correction du chemin de
modules dans le `.jucer` via Projucer, presets supplémentaires
utilisateur, metering de sortie.
