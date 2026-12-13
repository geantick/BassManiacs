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

12. ✅ **Switch AMP SVT/Bassman + options Tier 1 (12/12)** : nouveau
    paramètre `AMP_BASSMAN` (bouton « AMP: SVT/BASSMAN » à droite de
    DRIVE, texte synchronisé par timer 20 Hz avec l'automation hôte).
    SVT (défaut, rétrocompatible) : sélecteur médiums 5 positions
    220/450/800/1,6k/3k (`MID_FREQ`, défaut 800 Hz proche de l'ancien
    600 Hz fixe), Bass shelf @55 Hz (40 Hz au manuel SVT-CL),
    Treble @4 kHz, **Ultra Lo** (pic −9 dB @500 Hz) et **Ultra Hi**
    (shelf +9 dB @8 kHz, specs SVT-CL), saturation tanh asymétrique
    inchangée. Bassman : Bass @120 Hz, Mid fixe @500 Hz, Treble @3 kHz,
    courbe de drive plus douce, **Presence** simplifiée (pic +6 dB
    @4,5 kHz) et **Bright** type bright-cap (shelf treble +6 dB
    proportionnel à bas Gain, sur le lissage du gain). Les options
    d'un modèle sont désactivées dans l'autre (boutons grisés).
    Commun : **Pad −15 dB** (avant saturation, dans le lissage du
    Gain) + **LED CLIP IN** (pic d'entrée relevé en `atomic` côté
    audio, temporisation ~0,5 s côté éditeur) ; **cab de secours**
    quand aucune IR n'est chargée (HP 70 Hz + creux −6 dB @400 Hz +
    rolloff −6 dB @6,5 kHz) au lieu du préampli sec. Tone stack passé
    à 6 filtres (les 3 historiques + Ultra Lo/Hi/Presence), fondu
    ~20 ms et cache de coefficients étendus (mode, `MID_FREQ`,
    switches, bright). 4 presets ajoutés (SVT Growl, SVT Sub,
    Bassman Tweed, Bassman Bright ; les 6 historiques gardent leur
    index, voicing SVT par défaut). Vérifié par harnais JUCE :
    compat ancienne session (état sans les nouveaux paramètres →
    défauts SVT neutres), presets par modèle, formes d'onde
    SVT≠Bassman, pad (RMS ÷5), pic clip, Ultra Hi (+68 % à 8 kHz,
    +149 % à 12 kHz, neutre à 1 kHz) ; captures offscreen Luxury
    SVT/Bassman relues (layout des nouveaux boutons dans les zones
    libres, aucun chevauchement). ⚠️ Piège harnais : appeler
    `setPlayConfigDetails` avant `prepareToPlay`, sinon
    `getSampleRate()==0` et `updateToneStack()` sort immédiatement.
    Hors périmètre (Tier 2, plus tard) : préampli multi-étages,
    sag d'alimentation, tone stack Bassman interactif réel.
    Note : le shelf Bass SVT @55 Hz change le rendu des anciennes
    sessions (plus de sous-graves, moins de bas-mid) — voulu,
    conforme au manuel Ampeg.

13. ✅ **Metering de sortie (12/12)** : pic post-limiteur et gain
    reduction du limiteur, mesurés côté audio en `atomic`
    (`outputPeak` accumulé dans la boucle anti-NaN après
    `processLimiter`, `limiterGainMeter` publié en fin de
    `processLimiter`) et lus par le timer de l'éditeur (porté à
    30 Hz). Affichage dans `paint()` sur les deux cellules libres
    de la rangée du bas : **LIM GR** à gauche (barre remplie depuis
    la droite, 0 dB au bord droit, échelle 20 dB, orange→rouge,
    placée sous le losange du fond Luxury), **OUT** à droite (pic
    −60..0 dB, segments vert/jaune/rouge + ligne de crête à chute
    lente, chute du niveau ×0,82/tick, GR attaque immédiate /
    relâchement lissé ×0,15). Repaints partiels des deux zones
    seulement. Vérifié par harnais : signal fort + limiteur on →
    gain 0,598 (−4,5 dB) et pic post-limiteur 0,814 (< plafond
    −1 dBFS) ; limiteur off → gain 1,000 ; `takeOutputPeak()`
    remet à zéro. Captures offscreen relues en zoom sur la rangée
    du bas (Luxury + Classic, aucun chevauchement gênant).

14. ✅ **Tier 2 : préampli multi-étages + sag (12/12)** : la saturation
    Drive (monolithique tanh asymétrique par mode) devient une
    cascade de 3 étages `tanh(g·x+b)·s` séparés par des HP de
    couplage 1 pôle (fc 22 Hz SVT / 28 Hz Bassman, à rate ×4) : le HP
    bloque le DC du biais entre étages et crée l'interaction
    graves/saturation. SVT : (0,80/+0,10/1,20 · 0,90/−0,07/1,10 ·
    1,00/+0,05/1,00) ; Bassman : (0,75/+0,14/1,20 · 0,85/−0,10/1,10 ·
    0,95/+0,08/1,05) ; makeup post-HP ×1,35 (SVT) / ×1,50 (Bassman)
    pour restaurer des crêtes ≈1,2. **Sag d'alimentation** post-drive,
    pré-tone-stack, Drive uniquement : détecteur LP 120 Hz (pic sur
    le bloc, seuil 0,15→0,75), profondeur −4 dB Bassman / −1,5 dB SVT,
    attaque ~15 ms, relâchement ~250 ms, rampe linéaire intra-bloc ;
    retour doux à 1,0 en Clean. États HP/sag remis à zéro dans
    `prepareToPlay`. Mode Clean inchangé. Vérifié par harnais +
    simulation Python préalable de la cascade : offset DC résiduel
    1e-5 (les HP bloquent le biais), sag sur échelon ×2 en régime
    établi (ratio 0,762), relâchement à 96 % du niveau propre après
    40 blocs faibles, limiteur toujours opérant (GR −3,1 dB mesuré
    sur signal fort à 750 Hz). ⚠️ **Le rendu Drive change** par
    rapport au tanh unique (fondamentales plus douces à travers le
    cab de secours, niveau RMS 55 Hz moindre) : paramètres de presets
    inchangés, ré-écoute et probable remontée du Gain nécessaires —
    le Clean DI et les sessions non-Drive sont intacts.

15. ✅ **Les presets n'imposent plus IR LVL ni Volume (12/12)** :
    constaté à l'écoute — à chaque changement de preset, le niveau
    d'IR revenait à la valeur du preset (0 dB, +3 dB pour Modern
    Drive), obligeant à le rebaisser à chaque fois. `IR_GAIN` et
    `VOLUME` sont des réglages de sortie/cab de l'utilisateur :
    retirés de la structure `Preset` et de `applyPreset()`. Un preset
    d'usine ne règle plus que le son de l'ampli (Gain, Bass/Mid/
    Treble, Drive, modèle, options). Vérifié au harnais : IR_GAIN
    −8 dB et Volume 0,8 personnalisés survivent à un changement de
    preset. Les sessions existantes gardent leurs valeurs (état
    APVTS inchangé).

16. ✅ **Le PAD −15 n'est plus imposé par les presets (12/12)** :
    même famille que l'item 15 — tous les presets d'usine avaient
    `inputPad=false`, donc changer de preset désactivait le pad
    d'une basse active. Le pad est un réglage d'instrument/utilisateur
    (comme IR LVL et le Volume) : champ retiré de `Preset` et de
    `applyPreset()`. Il reste sauvegardé en session via l'APVTS,
    comme avant. Vérifié au harnais : pad activé par l'utilisateur,
    il survit à l'application d'un preset Bassman.

17. ✅ **Tone stack Bassman réel (FMV 5F6-A, 12/12)** : le mode
    Bassman abandonne les 3 biquads simplifiés pour le réseau RC
    passif interactif du 5F6-A, valeurs « factory » Robinette
    (slope 100k, C treble 250pF, C bass .1uF, C mid .02uF, pots
    Treble 250k subdivisé par son curseur = sortie, Bass 1M en
    rhéostat, Mid 25k subdivisé par son curseur, source 1,3k
    cathode follower, charge 1M). Implémentation MNA 7 nœuds avec
    compagnons trapézoïdaux des condensateurs : matrice de
    conductances inversée (Gauss-Jordan double) seulement quand un
    pot a bougé au-delà de 1e-4 (valeurs lissées existantes), états
    par canal, makeup +6,7 dB fixe (perte d'insertion à 100 Hz à
    midi). Presence/Bright conservés en filtres séparés après le
    stack. Prototype Python préalable : réponse analogique nodale
    (scoop à midi −16,5 dB @400 Hz, creusé à −24 dB mid min) puis
    simulation temporelle trapézoïdale fidèle à <0,1 dB jusqu'à
    6,4 kHz (le backward-Euler dérivait de 0,8 dB — écarté).
    Vérifié au harnais C++ en ratios à fréquence fixe (attendus
    analogiques entre parenthèses) : Bass min @100 Hz −8,6 dB
    (−9,0), Mid min @800 Hz −7,6 dB (−7,6), Treble max @6,4 kHz
    +5,1 dB (+5,1). Le mode SVT garde son tone stack biquad
    inchangé. ⚠️ Le caractère Bassman devient celui du vrai
    circuit : scoop marqué à midi, knobs fortement interactifs,
    Mid qui « monte » en perdant des médiums quand on le baisse —
    les presets Bassman Tweed/Bright sont à ré-écouter/re-voicer.

18. ✅ **Presets utilisateur + fenêtre 600×404 (12/12)** : boutons
    **SAVE PRESET / LOAD PRESET** dans un nouveau bandeau bas
    (fenêtre portée de 350 à 404 px de haut, fond Luxury régénéré
    1200×808 par `tools/make-background.py`, rangée basse décalée
    de +30 px, losanges du fond laissés à leur place relative).
    Un preset utilisateur est un fichier XML dans
    `~/Documents/bassmaniacs-config/presets/` : état APVTS complet
    (IR LVL, Volume et Pad inclus — rappel complet, contrairement
    aux presets d'usine) + chemin de l'IR courante rechargée si le
    fichier existe. Le nom du preset chargé/sauvé remplace
    « Custom » dans l'affichage et est persisté en session. Le
    label de version du plugin (`ProjectInfo::versionString`)
    s'affiche en bas à droite. Vérifié au harnais (aller-retour
    fichier : Gain/modèle/pad restaurés, fichier absent → false)
    et en captures offscreen (bandeau sans chevauchement, les
    deux peaux régénérées à 404). ⚠️ Dans REAPER, une instance dont
    la fenêtre était sauvegardée à 350 px peut ouvrir rognée en bas
    : redimensionner la fenêtre une fois pour retrouver le bandeau.

19. ✅ **Bump 1.1.0 + chemin de modules corrigé (12/12)** : version
    portée à 1.1.0 via `Projucer --set-version 1.1.0` (CLI, même
    Projucer 8.0.12 que le projet : churn limité aux chaînes de
    version dans les 3 exporters + `JuceHeader.h`/
    `JucePluginDefines.h` ; le label de version de l'éditeur suit
    automatiquement). Chemins de modules de l'exporter LINUX_MAKE
    corrigés dans le `.jucer` : `../../juce` (inexistant) →
    `../../../soft/JUCE/modules` (relatif au dossier projet) ;
    inchangés pour VS2026 (chemins Windows de la machine de build
    Windows) et Xcode. Les chemins restent de toute façon inertes
    tant que `useGlobalPath=1` (c'est le chemin global de Projucer
    qui alimente le Makefile, inchangé). `BinaryData.cpp` régénéré
    par Projucer restauré depuis le commit précédent (mêmes données,
    formatage du script de fond conservé, LF restauré dans
    `BinaryData.h`) : le diff final ne contient que versions +
    chemins. Build Release revérifié après resave, harnais vert,
    capture avec label « v1.1.0 ».

20. ✅ **Niveaux de sortie des presets contrôlés + compensation IR
    recalibrée (13/12)** : constat à l'écoute (enregistrement basse à
    pic −20,6 dBFS) — la plupart des presets sortaient dans le rouge,
    l'utilisateur devait redescendre IR LVL/VOL à chaque fois. Mesures
    au harnais (extrait réel 60 s, IR EBS 410, limiteur off) : écart de
    **16,6 dB RMS** entre presets (Clean DI −14,7 → SVT Growl +2,0 dBFS,
    pics jusqu'à +11,8 dBFS) et, avant même les presets, **+15 dB RMS**
    dus à l'IR seule (Clean DI avec IR vs sans IR). Deux causes :
    (a) aucun alignement de niveau entre presets (la saturation
    multi-étages + makeup ×1,35/×1,50 pousse les presets Drive bien
    au-dessus des Clean) ; (b) la compensation IR fixe ×8 suppose un
    signal décorrélé large bande (gain JUCE −18 dB), alors qu'une basse
    réelle obtient ~−4 dB dans la passe-bas 80-125 Hz de l'IR
    normalisée → ~+14 dB de trop, pour toutes les IR du pack Shift
    Line (+13,5 à +17,1 dB mesurés sur les 12). Correctifs :
    (a) champ `trimDb` interne par preset (pas un knob, ne touche pas
    VOLUME/IR_GAIN/PAD — philosophie items 15/16 préservée), appliqué
    après l'IR avec le Volume, lissé ~20 ms, persisté en session et
    dans les presets utilisateur (attribut `presetTrimDb`, repli sur
    l'index du preset pour les anciennes sessions). Valeurs mesurées
    au harnais, entrée normalisée pic −12 dBFS, RMS aligné sur
    Clean DI : Finger −8,3 / Pick −10,0 / Modern −11,2 / Sub Dub −3,8 /
    Slap −7,7 / Growl −11,8 / SVT Sub −0,8 / Tweed −6,7 / Bright −0,5 dB.
    (b) `computeIrCompensationGain()` : à chaque chargement d'IR, DFT
    directe (80/100/125 Hz, moyenne géométrique × facteur JUCE exact
    0,125/√Σh²), compensation = inverse, bornée [0,25..16] — la
    passe-bas de l'IR sort à 0 dB quel que soit le niveau de sweep
    d'origine. Validé sur les 12 IR du pack (écart-type 0,47 dB vs
    niveaux harnais). Résultats harnais après correctif : à l'entrée
    standardisée, les 10 presets à ±0,1 dB RMS (pics ≤ −8,4 dBFS) ;
    sur l'enregistrement réel de l'utilisateur, écart résiduel max
    5,1 dB (les Drive saturent déjà à bas niveau d'entrée, les Clean
    sont linéaires — physique incompressible avec un trim fixe ; pics
    ≤ −13,8 dBFS, plus rien dans le rouge) ; sans IR, alignement à
    0,5 dB et bascule IR↔secours à ~1 dB près (au lieu de ~15).
    Entrée très chaude (pic −3,3) + limiteur : plafond −1 dB respecté.
    ⚠️ Les sessions/presets sauvegardés avant cet item ont leur
    IR LVL calibré à l'ancienne compensation (ex. −13 dB) : après
    mise à jour, remettre IR LVL autour de 0 dB. Version inchangée
    (1.1.0) : bump à faire après validation à l'écoute (il faut
    restaurer les dépendances `/tmp/opencode/juce-deps` pour un build
    propre — cf. l'en-tête de ces notes ; le build du 13/12 a été
    incrémental sur les objets de décembre, seuls Processor/Editor
    recompilés, installation non faite REAPER ouvert).

21. ✅ **Esthétique : potards ronds dorés, clé de fa, cadre respecté
    (13/12)** : retour utilisateur après l'item 20 — les potards
    GAIN/BASS/.../VOL « sont noirs », envie d'un aspect plus rond et
    doré sur le dessus, d'une clé de fa stylisée sur le fond, et
    signalement de boutons « limite de cadre ». Changements :
    (a) `CustomKnob::drawRotarySlider` refait : cercle parfait plus
    grand (marge interne 10→4 px), ombre portée, bague extérieure
    dorée, corps bronze en dégradé radial, **capuchon doré fondu sur
    le dessus** (dégradé vertical clipé au cercle), reflet
    spéculaire, lumière sur le bord bas, index effilé or et moyeu
    doré (Luxury) ; en Classic, bakélite conservée mais relevée
    (dégradé radial + reflet + liseré chaud), index ivoire.
    Piège évité au passage : `Path::addArc` sans
    `startAsNewSubPath=true` relie l'arc au point courant (0,0) et
    trace un trait parasite jusqu'au coin du slider — vu sur la
    première capture, corrigé.
    (b) Clé de fa sur le fond (`tools/make-background.py`) : glyphe
    U+1D122 de **Noto Music** rendu en PIL (repli : absence de la
    police = pas de clé, pas de crash) — emblème doré à gauche du
    logotype « BassManiacs », plus un **filigrane** discret (alpha
    42/255, hauteur 330 px image) centré derrière la rangée de
    potards, visible dans les intervalles. BinaryData mis à jour
    par le script comme avant (34 Ko).
    (c) Layout rentré dans le cadre : barre du haut à 24 px des
    bords (STYLE ne touche plus le bord droit, « < » n'est plus
    collé au bord gauche, label preset resserré à 108 px pour
    dégager le nouveau logo), zone des sliders rentrée de 12 px
    (VOL ne chevauche plus le liseré intérieur), toggles de gauche
    à x=24, AMP/MID_FREQ terminés à 568 px, metering et label de
    version rentrés aussi (version finissait à 580 px, sur le
    cadre), bandeau presets utilisateur remonté à y=367 (entière-
    ment au-dessus du bord bas du panneau) et segment inférieur du
    liseré interrompu derrière ce bandeau et le label de version.
    Vérifié par captures offscreen des deux peaux (harnais
    `createComponentSnapshot`, preset Modern Drive + IR EBS) :
    aucun chevauchement, potards dans le liseré, DSP inchangé
    (harnais niveaux : résultats item 20 identiques au dixième de
    dB près). Binaire installé (mv atomique, REAPER arrêté).

22. ✅ **Presets utilisateur dans le cycle de défilement + dossier
    débloqué (13/12)** : bug rapporté — après un SAVE PRESET, faire
    défiler les presets d'usine faisait « disparaître » le preset
    utilisateur, à recharger manuellement à chaque fois. Cause
    double : (a) le cycle ‹ › ne connaissait que les 10 presets
    d'usine ; (b) worse, le dossier des presets utilisateurs
    (« ~/Documents/bassmaniacs-config/presets/ ») **n'existait pas** :
    `bassmaniacs-config` était un fichier (ancien état standalone
    d'avril 2026) qui empêchait `createDirectory()` — les
    sauvegardes partaient où l'utilisateur naviguait dans le
    sélecteur (son preset retrouvé dans `~/Music/presets-bassman/`).
    Correctifs : navigation unifiée `getNumSelections()` /
    `getCurrentSelectionIndex()` / `applySelection()` (usine puis
    fichiers utilisateur triés naturellement, boucle complète) ;
    `getCurrentPresetDisplayName()` pour le label. Côté machine :
    le fichier bloquant renommé en
    `bassmaniacs-config.fichier-etat.bak`, le dossier `presets/`
    créé et les deux presets existants copiés dedans
    (`SubDubBassman.xml`, `preset-test.xml` — originaux laissés en
    place dans `~/Music/presets-bassman/`). Robuste au cas où :
    `getUserPresetsDirectory()` retombe sur
    `~/Documents/BassManiacs-presets/` si le dossier principal ne
    peut pas être créé. Vérifié au harnais dédié : sauvegarde
    (Gain distinctif 1,234), défilement usine, retour au preset
    utilisateur par le seul cycle (nom + Gain restaurés), boucle
    dernier → premier, suppression retirée du cycle — tous OK.

23. ✅ **Six peaux : Classic, Luxury, Steampunk, Thrash, Fender, Ampeg
    (13/12)** : le bouton STYLE devient un cycleur de peaux (nom court
    de la peau active affiché sur le bouton + tooltip). Le booléen
    `luxurySkin` devient un index `skinIndex` persisté en session
    (attribut `skinIndex`, repli sur l'ancien booléen pour les
    sessions antérieures ; `get/setLuxurySkin()` conservés en
    compatibilité). Architecture : une `SkinPalette` par peau
    (panneau/accent/losanges du fond, bague/corps/capuchon des
    potards, dégradés et textes des boutons, couleur des labels et
    des textboxes) consommée par `CustomKnob`, `paint()` et
    `updateSkinColours()`. Le fond des peaux non-Luxury est le même
    `background.png` **recoloré à la volée** (`makeSkinBackground`,
    mis en cache par peau) : classification des pixels du fond
    d'origine (doré → accent interpolé selon la luminance, sarcelle
    → couleur des losanges, panneau sombre → dégradé panneau, gris
    clairs → inchangés teintés). Piège vu en capture : les pixels du
    panneau ont une faible saturation et tombaient dans la branche
    « gris neutres » — la branche panneau doit tester la luminance
    (< 95) AVANT les gris, sinon Fender reste sombre. Palettes :
    Steampunk cuivre/brun patiné, Thrash noir/rouge sang (potards
    rouges), Fender tweed clair (panneau tan, textes sombres,
    textboxes crème), Ampeg noir/argent (losanges bleus). Luxury
    inchangée (fond d'origine sans recoloration), Classic inchangée
    (V4). Vérifié par captures offscreen des 6 peaux (toutes
    lisibles, Fender comprise) et harnais presets utilisateur
    toujours vert. Binaire installé (REAPER arrêté).

24. ✅ **Peau Cabinet (maquette ampli tolex doré de l'utilisateur)
    (13/12)** : septième peau (index 6, bouton STYLE « Cabinet »)
    d'après la maquette IA fournie (ampli doré, grille en haut, logo
    script, grande clé de fa dorée/sarcelle, potards noirs à bague
    dorée et index turquoise, boutons sarcelle). Organisation
    adaptée à nos contrôles : mêmes coordonnées que les autres
    peaux, mais fond dédié `Source/background-cabinet.png` généré
    par `tools/make-background.py` (`make_cabinet_image`) : cadre
    tolex grainé doré, bandeau grille en croisillons avec **poignée**
    centrale et logo **script Z003 (Chancery URW)** — réduit et
    remonté après capture (à 88 px + soulignement, il barrait les
    labels MID/TREBLE ; à 58 px centré y=52 image il passe au-dessus),
    grande clé de fa Noto Music en trois couches (ombre sarcelle,
    or, reflet) centrée derrière les potards, étincelles, équerres
    de coins métalliques à vis, losanges sarcelle. Potards style
    `knobStyle=2` : corps noir brillant, bague dorée resserrée
    (×0,86) pour laisser la place à **11 graduations dorées** autour,
    index effilé sarcelle et point central sarcelle ; boutons
    sarcelle sombre à liseré doré, texte doré, labels dorés,
    textboxes sarcelle quasi opaques. `BinaryData` étendu proprement
    à 3 ressources par le script (tableau `temp_binary_data_2`, hash
    djb31 du nom manglé `background_cabinet_png` = 0xb3e1b631 vérifié
    contre les deux ressources existantes, listes et
    `namedResourceListSize` mis à jour, entrée ajoutée au `.jucer`
    pour les futurs resaves Projucer). Vérifié en capture offscreen
    (peau 6, labels dégagés, aucun chevauchement gênant ; le bout de
    la queue de la clé touche à peine le « S » de SATURATION, le
    texte reste lisible) et non-régression Luxury/Classic.
    Binaire installé.

25. ✅ **Classic : labels des potards descendus et dé-superposés du
    titre (13/12)** : retour utilisateur en capture — en peau Classic,
    les labels GAIN/BASS/MID/TREBLE/IR LVL/VOL passaient dans le titre
    « BASSMANIACS » (TRE… tronqué derrière). Cause racine : le titre
    Classic réglerait la police du Graphics en 26 pt Bold sans la
    réinitialiser, et les labels des potards (dessinés ensuite sans
    `setFont` explicite) héritaient de cette police démesurée — en
    Luxury, aucun titre n'est dessiné dans `paint()`, les labels
    gardaient la police par défaut et tout allait bien. Correctifs :
    police explicite 15 pt avant les labels (toutes peaux, identique
    au rendu Luxury d'avant), labels descendus de 8 px en Classic
    uniquement (`knobLabelDy` −7 au lieu de −15), titre Classic
    réduit à 22 pt et décalé de 24 px à droite (il mordait sur le
    bouton preset « > »). Vérifié en captures offscreen Classic +
    Luxury : plus aucun chevauchement, Luxury inchangée. Installé
    par mv atomique (REAPER en cours : redémarrer pour charger).

26. ✅ **Classic : gros labels conservés, baissés au-dessus des
    potards (13/12)** : retour utilisateur sur l'item 25 — il préfère
    les gros labels d'origine, juste descendus de quelques pixels
    (« ils sont haut par rapport aux boutons »). En Classic : labels
    en 20 pt Bold (à 26 pt, « TREBLE » débordait de sa colonne de
    96 px et heurtait ses voisines) avec décalage dy=+2 (au lieu de
    −15) — ils passent sous le titre et juste au-dessus des potards.
    Les autres peaux gardent le 15 pt à dy=−15 inchangé. Vérifié en
    capture Classic (TREBLE entier, aucun contact titre/labels/
    potards). Binaire installé par mv atomique.

27. ✅ **Labels des potards descendus sur toutes les peaux (13/12)** :
    retour utilisateur après l'item 26 — les labels étaient aussi un
    peu trop hauts sur les autres thèmes. `knobLabelDy` des peaux non-
    Classic passe de −15 à −5 (10 px plus bas, police 15 pt inchangée) :
    plus près des potards, et sur Cabinet dégagés du logo script
    (qui finit vers y≈36 éditeur). Classic inchangé (item 26).
    Vérifié en captures Luxury et Cabinet. Binaire installé.

28. ✅ **Anti-clic : fondus Drive et modèle d'ampli (13/12)** : bug
    rapporté — à chaque changement de preset ou d'activation du
    Drive, un son désagréable sortait, **même sans lecture**. Reproduit
    et mesuré au harnais (silence d'entrée, limiteur off) : activation
    Drive à vide = pic **−19,3 dBFS** (thump audible), preset
    Clean→Drive −21,9, SVT↔Bassman en Drive −33,8/−29,1, alors qu'un
    changement de preset même ampli/Drive était déjà inaudible
    (−135 dB, les lissages de pots suffisaient) et le PAD sans effet.
    Causes : (a) le booléen DRIVE_ON basculait la saturation d'un bloc
    à l'autre sans fondu, et la voie Drive n'était pas calculée en mode
    Clean — ses HP de couplage, figés à 0, encaissaient le pas des
    biais tanh à la réactivation (décroissance ~22 Hz audible) ;
    (b) le changement de modèle sautait les paramètres d'étages
    (gains/biais/makeup/HP) et remplaçait le tone stack d'un coup,
    l'autre stack dépérissant en standby (condensateurs MNA figés).
    Correctif : **les deux voies sont toujours calculées et fondues**
    — mixes `smoothedDriveMix` (Clean↔Drive) et `smoothedAmpMix`
    (SVT↔Bassman), lissés ~20 ms avec rampe **linéaire intra-bloc**,
    appliqués aux cascades de préampli des deux modèles (états HP
    séparés par modèle) et aux deux tone stacks (tampon temporaire,
    `processBassmanStack` borné au nombre d'échantillons du bloc).
    Au passage : présence/bright dédoublés (variable SVT gatée +
    variable Bassman libre, les deux stacks étant toujours actifs),
    fréquence du sélecteur médiums SVT lissée en continu (Hz), sag
    dont la profondeur s'interpole entre modèles et se ponde par le
    mix Drive (détecteur toujours actif). Mesures après correctif
    (même harnais) : tous les scénarios ≤ **−120 dBFS** (plancher
    numérique du silence ≈ −191 dB) — Drive on −136,9, SVT→Bassman
    −127,0, Bassman→SVT −141,6. Régime établi **strictement
    inchangé** : harnais niveaux identique à l'item 20 au centième
    de dB (entrée standardisée et entrée très chaude + limiteur),
    harnais presets utilisateur toujours vert. Coût CPU : ~2× le
    préampli/tone-stack, négligeable devant l'oversampling ×4.
    Binaire installé.

29. ✅ **Anti-clic en lecture : gains rampés, coefficients par
    sous-blocs, et bug du sag corrigé (13/12)** : retour utilisateur
    après l'item 28 — plus de clic à vide, mais il subsistait en
    lecture. Harnais dédié (signal continu, saut max d'échantillon
    après événement vs régime établi) : Gain ×33, presets ×24-27,
    Treble ×14, UltraHi ×7, Drive off ×4,8, AMP ×11 en premier bloc.
    Trois causes, trois correctifs :
    (a) **Gains appliqués constants par bloc** (gain d'entrée préampli,
    gain IR, volume×trim final) : chaque marche d'escalier entre blocs
    est une discontinuité de forme d'onde en présence de signal.
    Désormais rampés **échantillon par échantillon en smoothstep**
    (dérivée nulle aux raccords) sur tout le bloc, comme les mixes
    Drive/Ampli de l'item 28. Gain ×33→×1,5, Volume ×1,7→×0,6.
    (b) **Sauts de coefficients des filtres** par bloc entier (pots
    lissés en exponentielle ~20 ms : 41 % du trajet dès le premier
    bloc de 512). Correctif retenu : `updateToneStack(dt)` appelé
    **tous les 32 échantillons** dans la section EQ — les coefficients
    des deux stacks avancent en petits pas (×~12 plus petits), aucun
    état dupliqué. Une première tentative (fondu ancien/nouveau
    coefficients sur tampons séparés) a été mesurée puis **retirée** :
    les états des filtres JUCE sont partagés entre les deux passes, la
    passe « anciens coefficients » polluait l'historique (Bass ×77 !).
    Treble ×13,6→×1,4, UltraHi ×7,1→×0,9, presets même ampli →×0,9.
    (c) **Bug du sag** (le vrai coupable des pics restants, localisé
    par instrumentation temporaire : saut de +0,046 exactement une
    latence de limiteur (96 éch.) après la frontière de bloc) : le
    gain de sag n'était appliqué que si `sagGainPrev != sagGainSmooth`.
    Dès que le gain convergeait en float (attaque rapide, cible
    constante quand `amount` sature à 1), les blocs suivants passaient
    le signal **à l'unité** au lieu de ×gainSag, puis le réappliquaient
    dès que la cible bougeait — marche de niveau à chaque bascule
    Drive/Ampli/preset, et même spontanée après ~200 ms de sceau
    constant. Le gain du sag est maintenant appliqué **à chaque bloc**
    (rampe constante quand il ne bouge pas). Résultats finaux au
    harnais lecture : tous les scénarios ≤ ×2 du régime établi au
    premier bloc (les ratios résiduels sont la pente naturelle de la
    forme d'onde de destination pendant un fondu, pas des
    discontinuités) ; à vide inchangé (≤ −134 dB) ; niveaux des
    presets toujours identiques à l'item 20 au centième de dB
    (le sag intermittent ne faussait pas la calibration : l'étape
    « sauté » ne durait qu'un bloc avant réapplication... en moyenne
    proche du régime correct). Instrumentation temporaire retirée.
    Binaire installé.

30. ✅ **Standalone Linux packagé + workflow CI Windows/macOS (13/12)** :
    phase suivante demandée par l'utilisateur (« Linux en local, et
    essayons le workflow pour les autres »).
    - **CMakeLists.txt** (nouveau, en parallèle du .jucer qui reste la
      référence Projucer) : `juce_add_plugin` VST3+Standalone,
      JUCE 8.0.12 via FetchContent, `NEEDS_CURL TRUE` (indispensable
      sous Linux : JUCE ne lie libcurl que sur demande explicite,
      sinon références indéfinies au link), `COPY_PLUGIN_AFTER_BUILD
      FALSE`. Build local complet vérifié (mêmes commandes que la CI,
      avec `FETCHCONTENT_SOURCE_DIR_JUCE=/home/tom/soft/JUCE` et les
      headers X11 extraits dans /tmp faute de -dev installés) :
      standalone + VST3 liés, harnais niveaux identique au build
      Projucer au centième de dB.
    - **`.github/workflows/build.yml`** : jobs ubuntu-22.04 /
      windows-latest / macos-latest (universel arm64+x86_64, non
      signé), artefacts Standalone+VST3. YAML validé localement ;
      le job Linux rejoue exactement les commandes testées ici
      (deps apt dont libcurl4-openssl-dev). **Non encore exécuté** :
      aucun remote GitHub sur ce dépôt (pas de `gh` non plus) —
      à pousser par l'utilisateur (repo vide + `git remote add
      origin … && git push -u origin master`), premier run à
      surveiller côté Windows/macOS.
    - **`tools/package-linux.sh`** : assemble
      `dist/BassManiacs-<version>-linux-x86_64.tar.xz` (13 Mo) depuis
      le build LinuxMakefile : binaire standalone, bundle VST3,
      lanceur .desktop, icône 256×256 (ffmpeg depuis l'artwork),
      presets d'exemple du dossier utilisateur, README (dépendances
      runtime) et `install.sh` (installation ~/.local + ~/.vst3 +
      ~/.local/share, presets copiés sans écraser). `dist/` ajouté
      au .gitignore. Paquet du 13/12 testé : archive vérifiée,
      standalone packagé lancé 8 s sans crash.

31. ✅ **Noms génériques avant diffusion + page de démo en ligne
    (13/12)** : les marques « SVT » (Ampeg) et « Bassman » (Fender)
    posaient un risque de droits dès lors que le plugin/la page sont
    publics et téléchargeables. En amont de la démo :
    (a) libellés affichés génériques committés en `f8d3279` —
    presets « Stack Growl/Sub », « Tweed Classic/Bright », bouton
    « AMP: STACK/TWEED », peaux « Tweed » et « Noir » (indices et
    sons inchangés) ;
    (b) renommage complet Bassman → **Lowman** committé en
    `2d67399` (variables, `update/processLowmanStack`, tampon,
    champ de preset) **avec migration** de l'identifiant de paramètre
    `AMP_BASSMAN` → `AMP_LOWMAN` à la restauration des sessions et
    des presets utilisateur — les anciens fichiers continuent de
    charger (vérifié au harnais : preset ancien format lu,
    `AMP_LOWMAN`=1, Gain restauré). Le nom « Amp Model » affiché dans
    les DAWs est inchangé ; les commentaires internes décrivent
    toujours les circuits réels (référence nominative descriptive).
    ⚠️ Un incident de renommage a été rattrapé dans la foulée :
    le remplacement naïf « Bassman→Lowman » avait aussi touché
    `Bassmaniacs…` (classe C++) en « Lowmaniacs… », restauré avant
    build — vérifié par grep (plus aucun « bassman » hors
    « Bassmaniacs » légitime).
    (c) **Page de démo** (`tools/demo/`) : `render.cpp` (CLI de rendu
    hors-ligne sur le vrai processeur, `--list-presets` JSON),
    `build-renderer.sh`, `server.py` (stdlib uniquement : page,
    `/api/presets`, `/api/render` JSON+base64 → wav, téléchargements
    Linux, sémaphore 2 rendus, limites 32 Mo, temporaires nettoyés),
    `index.html` (dépôt de fichier audio + IR optionnelle, preset,
    potards en dB convertis en unités brutes, A/B original/traité,
    téléchargement du rendu, boutons VST3/standalone — Windows/macOS
    via `REPO_URL` à renseigner). Testée de bout en bout en local
    (port 8931, 8765 étant déjà pris par KnobLab) : presets servis,
    rendu POST identique au CLI direct (mean/max au dixième de dB),
    téléchargement Linux OK, syntaxe JS vérifiée (node --check).
    Aucune IR tierce embarquée (les IR sont fournies par le visiteur)
    et disclaimer de marques en pied de page. Reste à héberger
    (reverse-proxy HTTPS) et à brancher `REPO_URL` sur les Releases
    du workflow CI.

32. ✅ **Écoute live sur la page de démo (13/12)** : les réglages
    s'appliquent désormais **pendant l'écoute** du fichier déposé, sans
    ré-rendu complet. Architecture : le moteur de rendu gagne un mode
    `--stream` (lecture fichier → PCM float32 stéréo entrelacé sur
    stdout, bloc par bloc ; stdin en trames `P`+JSON de réglages et `Q`
    pour quitter ; pré-roll 0,25 s à la reprise pour chauffer les
    états ; offset `--start-sec` honoré à l'échantillon près). Le
    serveur (`server.py`) gère des sessions live : processus moteur
    dédié par session, pompe stdout→file, flux HTTP cadencé temps réel
    (avance initiale 0,35 s) vers le client, `POST /api/live/settings`
    qui pousse les réglages dans le stdin du moteur entre deux blocs
    (les lissages anti-clic du plugin font le reste — aucun clic aux
    bascules, items 28/29). La page reçoit le flux via `fetch` +
    AudioWorklet (buffer de départ 4096 échantillons, contre-pression
    à 1 s d'avance, position suivie depuis le compteur du worklet),
    pousse chaque changement de potard/preset en direct (débounce
    200 ms) et reprend à la position jouée après une pause. Latence
    perçue ~0,3–0,5 s en local : adaptée à la pré-écoute de réglages
    sur fichier, pas au jeu en direct (rôle du standalone). Vérifié de
    bout en bout en local : session démarrée, flux cadencé (4,4 s
    d'audio reçues en 4,0 s murales), preset changé en direct à
    t=+1,5 s sans rupture, stop nettoyant la session (404 ensuite).
    Le rendu fichier (item 31) reste disponible en parallèle.

33. ✅ **Latence de l'écoute live resserrée (13/12)** : retour
    utilisateur — « plusieurs secondes » de délai perçu sur les
    réglages en écoute live, perturbant pour régler à l'oreille.
    Le pipeline d'origine accumulait : avance initiale serveur
    0,35 s + file de session 256 blocs + seuil anti-inondation client
    à 1,0 s d'avance + buffer de départ worklet 4096 échantillons +
    débounce 200 ms. Resserrage complet : pipe stdout du moteur
    réduite à 8 Ko (F_SETPIPE_SZ), file de session à 2 blocs de
    8 Ko, avance initiale serveur 0,03 s, contre-pression client à
    0,06 s d'avance, départ worklet à 1024 échantillons, débounce
    40 ms. Au passage, **bug de suivi corrigé** : la position jouée
    et l'avance étaient comptées en trames mélangeant la fréquence
    du fichier (48 kHz) et celle de l'appareil (souvent 44,1 kHz) —
    l'avance « trames » croissait alors indéfiniment et le client
    mettait en tampon des secondes d'audio. Le worklet rééchantillonne
    désormais en position fractionnaire (ratio fichier/appareil via
    processorOptions) et rapporte la position en **secondes** ;
    la page affiche la latence de sortie déclarée par l'appareil
    (`outputLatency + baseLatency`). Délai réglage→flux mesuré au
    socket après resserrage : ~7 ms (le reste est la latence de
    sortie du navigateur/appareil, inhérente au live navigateur).

34. ✅ **Dépôts MP3 sur la démo : transcodage serveur (13/12)** :
    retour utilisateur — l'écoute live échouait sur un fichier
    `.mp3` (« Expecting value: line 1 column 1 »). Cause : JUCE ne
    lit pas le MP3 par défaut (`registerBasicFormats` = WAV/AIFF/
    FLAC, MP3 derrière `JUCE_USE_MP3AUDIOFORMAT` avec son disclaimer
    brevets) — le moteur refusait le fichier et le serveur lui-même
    transformait le stderr du moteur en erreur JSON cryptique.
    Correctif : le serveur transcode tout dépôt non-WAV/AIFF/FLAC
    en WAV via `ffmpeg` avant le moteur (rendu fichier **et** live,
    audio comme IR), et les échecs de démarrage du moteur remontent
    désormais leur vraie raison. Vérifié de bout en bout avec un
    MP3 + l'IR EBS 410 : session live OK (flux cadencé), rendu
    fichier OK (niveau au dixième de dB près de la référence WAV).

35. ✅ **Boucle de démo par défaut + page hébergeable gratuitement
    (13/12)** : la page charge désormais une boucle de démonstration
    pré-enregistrée (`docs/demo-loop.mp3`, 20 s extraites de
    l'enregistrement de l'utilisateur, fondues en tête/queue) :
    dès l'ouverture, le lecteur d'origine est prêt, « Traiter » et
    l'écoute live fonctionnent sans dépôt de fichier (repli
    `getSelectedAudioFile()` sur la boucle embarquée) ; déposer son
    propre fichier la remplace. La page a déménagé dans `docs/`
    (source unique, servie aussi par `server.py`) pour être
    hébergeable en **GitHub Pages gratuit** depuis le dépôt public :
    vitrine + téléchargements y fonctionnent tels quels, et le
    rendu/live s'y branchent via `?api=<url-du-serveur>` (mémorisé
    en localStorage, tous les appels API/downloads sont préfixés
    par `API_BASE`). Le serveur de rendu reste à héberger ailleurs
    (machine personnelle exposée par tunnel HTTPS type Cloudflare
    Tunnel offert par Cloudflare, ou VM gratuite type Oracle Cloud
    Free Tier) — voir `tools/demo/README.md`, section hébergement.
    Vérifié : page servie avec la note de boucle, `demo-loop.mp3`
    en 200 audio/mpeg, session live démarrée sur la boucle
    téléchargée via HTTP (960000 échantillons), syntaxe JS OK.

36. ✅ **CI macOS : `jmax<size_t>` explicite casse ARM/NEON (13/12)** :
    premier run GitHub Actions (déclenché par le push de
    l'utilisateur sur `geantick/BassManiacs`) : Linux ✅, Windows ✅,
    macOS ❌ à l'étape Build après 190 s. Log communiqué par
    l'utilisateur : erreur `implicit instantiation of undefined
    template 'juce::dsp::SIMDNativeOps<unsigned long>'` depuis
    `PluginProcessor.cpp:477` — `juce::jmax<size_t>(...)` explicite
    résout vers l'overload SIMDRegister de `juce_dsp.h`, non instancié
    pour `size_t` sur le chemin NEON d'Apple Silicon (invisible sous
    GCC x86_64 et MSVC où les deux overloads ne se télescopent pas de
    la même façon). Correctif : déduction de type simple
    (`juce::jmax(..., (size_t) 1)` / `jmin` idem, les deux seules
    occurrences du motif dans le plugin) + commentaire. Build Linux
    revérifié localement (aucun changement de comportement x86).
    Les artefacts Linux/Windows du run fautif sont récupérables
    dans l'onglet Actions ; le run suivant (après push du correctif)
    doit valider macOS — surveiller d'éventuelles erreurs NEON
    suivantes dans les TU non encore compilés au moment de l'arrêt.

37. ✅ **Version 1.2.0 + Release GitHub automatisée (13/12)** : bump
    1.1.0 → 1.2.0 via Projucer (`--set-version` + `--resave` :
    chaînes de version dans les 3 exporters + `JuceHeader.h`/
    `JucePluginDefines.h`, `BinaryData` restauré depuis HEAD —
    reformatage seul, données identiques, comme à l'item 19) et
    `CMakeLists.txt` aligné. Le workflow gagne un job **Release**
    (sur tag `v*`, après les builds) qui package chaque OS en un zip
    (standalone + VST3, retrouves par `find` dans les artefacts pour
    tolérer leur structure d'arborescence) + `SHA256SUMS.txt`, puis
    publie via `softprops/action-gh-release` (notes générées).
    La page de démo pointe ses boutons sur les assets de la release
    `v1.2.0` quand aucun serveur de démo n'est configuré
    (`REPO_URL=https://github.com/geantick/BassManiacs`).
    ⚠️ Incident rattrapé par capture : le remplacement global
    « BASSMAN→LOWMAN » de l'item 31 avait aussi frappé le titre
    Classic « BASSMANIACS » → « LOWMANIACS » (aperçu en capture
    offscreen de la peau Classic) ; restauré et revérifié avant
    tag. Le label de version v1.2.0 s'affiche dans l'éditeur.
    Tag `v1.2.0` poussé avec master via SSH (la clé de l'utilisateur
    sur cette machine) ; le run résultant produit la Release.

38. ✅ **Release v1.2.0 publiée + README public (13/12)** : le run
    du tag `v1.2.0` s'est terminé au vert sur les trois OS, et le job
    Release a publié la v1.2.0 avec ses trois zips
    (linux 14 Mo, windows 8 Mo, macos-universal 24 Mo) +
    `SHA256SUMS.txt`. Ajout d'un `README.md` racine (présentation,
    captures Luxury/Cabinet dans `docs/`, téléchargements, build)
    poussé via SSH. Reste à la charge de l'utilisateur : activer
    GitHub Pages (*Settings → Pages → master /docs*) pour la vitrine
    publique, et décider d'une licence de code (aucune pour le
    moment : binaires libres, code tous droits réservés par défaut).

39. ✅ **Anti-craquements du live + README anglais (13/12)** :
    retour utilisateur — claquements en écoute live sur la démo
    locale, et absence de version anglaise du README sur GitHub.
    (a) Craquements : le pipeline resserré de l'item 33 (avance
    0,03 s, file de 2 blocs, départ worklet 1024 éch.) était trop
    fragile — la moindre hésitation du moteur/serveur crée un trou
    de silence, et la reprise à sec en pleine forme d'onde claque.
    Correctifs : avance initiale serveur 0,09 s, file de session à
    16 blocs (la cadence borne toujours l'avance renvoyée, la
    profondeur de file n'ajoute pas de latence), sleep de cadence
    ≤10 ms, contre-pression client à 0,15 s, départ worklet à
    2048 échantillons, et **fondu de reprise** dans le worklet
    (rampe de gain sur 128 trames après chaque coupure, y compris
    au démarrage) — les micro-coupures restantes deviennent des
    baisses de niveau inaudibles plutôt que des clics. Test flux :
    5 s de consommation temps réel avec tweaks de volume chaque
    seconde, aucun trou >150 ms. Latence de tweak perçue : ~0,2 s
    en local (hors latence de sortie de l'appareil, affichée sur
    la page).
    (b) `README.en.md` : traduction anglaise complète de la page
    d'accueil du dépôt (mêmes captures et liens), reliée depuis la
    version française. La page de démo reste en français pour le
    moment (bascule FR/EN possible sur demande).

## Prochaine étape

Les binaires des items 20 à 29 sont installés dans
`~/.vst3/BassManiacs.vst3/` (mv atomiques, sauvegardes
`BassManiacs.so.bak-20261213-*`) : redémarrer REAPER pour charger
la dernière version, puis **IR LVL ≈ 0 dB** (l'ancienne
compensation faussait les réglages sauvegardés d'environ −14 dB),
faire le tour des sept peaux via STYLE (items 23/24) et vérifier que
le preset utilisateur sauvegardé (item 22, ex. `SubDubBassman`
dans le cycle ‹ › après les presets d'usine) revient tout seul
au défilement, basculer les presets d'usine à niveau quasi
constant (vérifier LIM GR/OUT, plus rien dans le rouge),
comparer avec/sans IR (écart ~1 dB attendu), puis la checklist
précédente (DRIVE, AMP SVT/Bassman et options, presets
Growl/Sub/Tweed/Bright, SAVE/LOAD PRESET). **Ré-écouter/re-voicer
les presets Drive** après le préampli multi-étages + sag
(item 14) et le tone stack Bassman réel (item 17) — le limiteur
se déclenchant moins, le caractère peut s'ouvrir. Bump de version
après validation (items 20 à 29).
Pistes restantes : aucune du backlog d'origine — tout est fait
(Tier 1 item 12, metering 13, Tier 2 items 14+17, presets 15/16/18,
niveaux 20, bump 19, anti-clics 28/29). Restent les ajustements à
l'écoute (re-voicing presets) et les idées neuves à inventer ensemble.

## Phases suivantes (demandées par l'utilisateur, 13/12)

1. **Version standalone Linux / Windows / macOS** : le projet JUCE
   génère déjà une cible Standalone (vérifiée en build Linux), mais
   seuls l'exporter LinuxMakefile est exploitable ici. Pour Windows
   (VS2026) et macOS (Xcode, signature/notarisation) il faudra soit
   les machines/VM ad hoc, soit un workflow CI (GitHub Actions :
   runners Windows/macOS buildant les exporters Projucer, artefacts
   à valider — non encore mis en place : le dépôt n'a pas de remote
   configuré). Le standalone Linux actuel embarque déjà l'éditeur
   complet et la persistance d'état via `~/.config/BassManiacs.settings`.
2. **Pédale d'effet hardware** : un Arduino seul est inadapté (pas de
   DSP audio temps réel pour ce plugin). La voie réaliste est un
   **Raspberry Pi 4/5** + interface audio (HAT I2S type HiFiBerry
   DAC+ADC, ou interface USB class-compliant), Pi OS Lite, hôte audio
   JACK/ALSA démarrant le plugin au boot (notre standalone VST3/standalone
   ou un mini-hôte JUCE headless à écrire), footswitch(s) GPIO ou MIDI
   pour bypass/preset suivant, latence visée < 10 ms. Détails (choix
   de carte audio, boîtier, alimentation) à concevoir ensemble.
