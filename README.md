# GLITCH-POP

Drum & bass à 174 BPM pour RG 40XXV: séquenceur 16 pas, 5 pistes de sons interchangeables (KICK, CLICK, GLITCH, SLICE, SUB),
stutter et dirty LPF pilotés par le stick, indépendants par piste.

## Télécharger (RG40XX V sous Knulli)

**[⬇ GLITCH-POP-knulli.zip](https://github.com/TRIGG-R/GLITCH-POP/raw/main/release/GLITCH-POP-knulli.zip)** · paquet d'essai, pas encore testé sous Knulli.

Installation directe sur la console, en SSH (`ssh root@ADRESSE_IP`) :

```bash
cd /userdata/roms/ports && curl -fL -o gp.zip https://github.com/TRIGG-R/GLITCH-POP/raw/main/release/GLITCH-POP-knulli.zip && unzip -o gp.zip && rm gp.zip
```

Puis Start → Game Settings → Update Gamelists, et Ports → GLITCH-POP. Quitter : tenir Start + Select.

![GLITCH-POP, écran principal](docs/images/main.png)

![Écran principal pendant un geste en boucle avec effet glitch](docs/images/main-stick.png)

*Captures générées par le mode de rendu de l'application (`--shot`).*

## Stick
- **X** = longueur de tranche du stutter · **Y** = hauteur · **rayon** = dirty LPF.
- Clic du stick tenu = enregistre un geste; relâché = boucle; appui bref = efface.

## Boutons
**A / B : configuration figée, voir l'avertissement en tête de [MANUAL.md](MANUAL.md) avant d'y toucher.**

Le détail complet est dans [MANUAL.md](MANUAL.md).

**Base**
| | |
|---|---|
| Haut / Bas | piste |
| Gauche / Droite | sample de la piste |
| L1 / R1 | curseur |
| **B tenu + Haut/Bas** | volume de la piste |
| **A** | mute (tap) · tenu + Gauche/Droite = grille |
| Y / X | nouvelle ligne / mutation |
| Menu | aide à l'écran |

**L2 tenu** : B freeze · A tape-stop · X roll · Y reverse · stick = filtre.
**R2 tenu** : filtre au stick ou à la croix · A = remise à zéro.

**Select tenu = édition** : B pose / enlève · A efface le pas (tenu = la piste) · X aléatoire · Y annule · Haut/Bas valeur · Gauche/Droite décale de 1/16 · L1/R1 longueur · L2/R2 rush. Select seul (tap) = page RHYTHM / RANDOM.

**Start tenu = actions** : B mute · X solo · A tout démuter · Y resync · Haut/Bas BPM · Gauche/Droite motif · L1/R1 vitesse · L2/R2 rush en direct. Start seul = lecture / stop.

**Start + Menu** = SETTINGS. **Start + Select tenus** = quitter.

## Sons
Sons synthétisés par piste (5 à 22, liste dans MANUAL.md §3). Ajoute tes WAV dans `banks/kick`, `banks/click`, `banks/glitch`, `banks/slice`, `banks/sub` (jusqu'à 24 par banque en tout,
mono ou stéréo, toute fréquence, 4 s max): ils apparaissent en fin de liste. Les sons SUB sont joués à hauteur de note: enregistre-les en fa 1 (43,65 Hz).

## Build
`make` (bureau, `./build/stutter --scale 2`), `make test` (rendu WAV hors ligne), `make shot`, `make arm64` (Docker).
Clavier: flèches = stick · WASD = croix · Z X C V = B A X Y · Q/E = L1/R1 · Entrée = Start · Maj droite = Select · Tab = Menu.

## Rhythmic ratios
Track lengths move in steps of 4 (4, 8, 12, 16) and track speeds in ratios of 2 (/4 /2 x1 x2 x4). RANDOM page: POLYMETER = RATIOS gives each track a typical length and speed so the cycles realign after 1 to 3 bars (3:4, 2:1 ...).

## Independent tracks
Each track has its own stutter / pitch / dirty LPF / freeze / tape-stop / roll / reverse and its own gesture loop. The stick and L2 act on the selected track only; the others keep what the stick left on them. Default kick: KICK HOUSE, four on the floor (HOUSE 4/4 style; the generator offers 4/4 often).

## SLICE
SLICE keeps two synth stabs (STAB MINOR, STAB RAVE) and adds 20 lo-fi techno sounds (dub chords, tape keys, acid, bleeps, metal, industrial hits, vinyl pop). Track names are bold and coloured, each with its own coloured tab.

The white glitch lines (inverted bands, flash lines, snow, interlaced flash) now appear only while the stick is moved.

## Style
High-contrast minimalist techno: pure black, white and grey, one signal-red accent, DIN Condensed Bold in capitals (font3.h). The selected track has an inverted label.

Flashy green and white trails follow the 3D rotation of the cylinder and of the stick trace / recorded gesture.

GLITCH track: sounds play 60% higher (rate 0.96).

Cylinder rings are 25% smaller (radius and modulation); the cylinder length is unchanged.

The joystick display is now part of the cylinder: its ring is an outer hoop that turns with the 5 rings (same white, same RGB fringe, same tilt and speed); the stick is a dot on its plane, the dirty LPF of the selected track a red arc. The stick trace and the recorded gesture are drawn at the cylinder centre, in white.

## Intro
A 3 s minimalist industrial intro (frame, registration marks, wordmark ED SATURA, progress line) plays at start; any button skips it and the tune starts when it ends. Put your own logo as `logo.bmp` next to the binary (glitchpop/logo.bmp) and it replaces the wordmark. `--nointro` disables it.

The animation (cylinder + joystick ring + stick trace) is centred at (420, 252): lower and more central.

## Incidents in the central animation
Each track throws its own 3D event into the cylinder at every hit: KICK = expanding shock waves + a camera jolt, CLICK = sparks, GLITCH = torn RGB arcs, SLICE = a cutting plane that sweeps along the axis, SUB = a deep wave that also stretches the cylinder. The rings are depth-cued (near = bright and thick, far = dim and thin).
