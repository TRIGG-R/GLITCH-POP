# GLITCH-POP — manuel et point de départ

Application de performance drum & bass / glitch pour l'Anbernic **RG40XX V** (ROCKNIX, aarch64, écran 640×480, **un seul stick**, anneau de 8 LED).
C + SDL2, rendu logiciel, tout au stick et aux boutons. L'interface est **en anglais**, ce manuel en français.
Version du 2026-12-06. Dernier état déployé sur la console: voir « État » plus bas.

---

## ⚠ Boutons A / B : configuration figée (validée le 2026-12-06) — NE PAS MODIFIER

- **B tenu = volume, A = mute**, comme sur les boutons gravés et à l'écran.
- Dans `src/main.c` : `SDL_CONTROLLER_BUTTON_A → B_A` et `SDL_CONTROLLER_BUTTON_B → B_B`. **Ne jamais réinverser.**
- Cela n'est vrai qu'avec la correspondance de la console (`SDL_GAMECONTROLLERCONFIG_FILE`, défini par `/etc/profile`). Le menu Ports la charge ; **un lancement par SSH sans `. /etc/profile` ne la charge pas et A/B paraissent inversés**.
- Si A/B semblent inversés : vérifier d'abord le mode de lancement, **pas** le code.

---

## 1. En une minute

- 5 pistes: **KICK · CLICK · GLITCH · SLICE · SUB**, séquenceur sur une grille de **64 cellules par mesure** (1/64), 174 BPM au départ.
- L'appli démarre sur une **tune complète**, avec le **KICK HOUSE en 4/4** (le kick par défaut, souvent proposé par le générateur).
- **Chaque piste est totalement indépendante**: son filtre, son volume, sa grille, sa longueur, sa vitesse **et ses effets de stick** (stutter, hauteur, destruction, freeze / tape-stop / roll / reverse, rafales de batterie). Le stick et L2 n'agissent que sur la piste choisie; les autres gardent ce que le stick y a laissé. Chaque piste a aussi sa propre boucle de geste (L3).
- Le **stick** joue le stutter: X = longueur de tranche, Y = hauteur, rayon = **dirty LPF** (le rayon ferme le cutoff de 14 kHz à ~120 Hz, saturé et résonant; remplace l'ancienne destruction bitcrush/fold). Quand tu le relâches, il **garde sa valeur** (réglable).
- Clic du stick (L3): **tenu = enregistre** le geste, relâché = boucle, tap bref = efface (et efface aussi le maintien).
- **Tap sur Select** = page RHYTHM / RANDOM. **Start + Menu** = page SETTINGS.
- Quitter: **Start + Select tenus 0,8 s**.

---

## 2. Commandes

Le bas de l'écran rappelle les touches de la couche active; **Menu** ouvre l'aide (même contenu, en grand).

### Couche de base (aucun modificateur)
| Touche | Action |
|---|---|
| Haut / Bas | change de piste |
| **Gauche / Droite** | **change le sample** de la piste (il est joué pour l'écoute) |
| L1 / R1 | curseur: **une unité de grille** de la piste (1/16 en G4, 1/64 en G16) |
| **B tenu + Haut/Bas** | **volume** de la piste (5 % par pas, grande jauge en bas à gauche) |
| **A** (tap) | mute / démute la piste (au relâchement) |
| **A tenu + Gauche/Droite** | **grille** de la piste: plus fine / plus grosse (G1 … G16) |
| **Y** | **nouvelle ligne aléatoire** pour la piste (selon les réglages RANDOM) |
| **X** | **mutation** de la ligne (une partie des pas et des coups fins est retirée au sort) |
| L3 (clic stick) | enregistreur de geste |

### L2 tenu — effets
- **L2 + B / A / X / Y** = freeze · tape-stop · roll (rush de snare qui accélère) · reverse.
- **L2 + stick** (expérimental) = filtre de la piste choisie: **X = cutoff** (±4 octaves à partir de la valeur au début du geste), **Y = résonance**. Au relâchement le filtre garde sa valeur. Le stutter reste figé pendant ce temps.

### R2 tenu — filtre (ladder 24 dB/oct)
- **Le stick pilote le filtre** (X = cutoff, ±4 octaves à partir de la valeur au début du geste; Y = résonance); les flèches font la même chose par pas. **Pendant R2, le contrôle principal du stick (stutter) est suspendu** et reprend au relâchement; le filtre garde sa valeur. **A** = remet le filtre de la piste à zéro.
- Un seul grand graphique montre la courbe réelle du ladder et un point sur le cutoff.

### Select tenu — édition
| Touche | Action |
|---|---|
| **Gauche / Droite** | **décale toute la piste d'un seizième de note (1/16 = un pas = 4 cellules)** (le motif boucle; le curseur suit; Y annule) |
| B | pose / enlève une note |
| Haut / Bas | valeur du pas (vide → normal → accent; SUB: hauteur en demi-tons, -12 … +24) |
| A | tap = efface le pas; **tenu 0,7 s = efface la piste** |
| X | nouvelle ligne aléatoire |
| Y | annule (d'abord le motif en attente, puis la dernière modification) |
| L1 / R1 | **longueur** de la piste: 4, 8, 12, 16 pas |
| **L2 / R2** | **rush** posé sur le pas: ×4 (1/64) / ×2 (1/32) |
| Select **tap** (sans autre touche) | ouvre / ferme la page RHYTHM / RANDOM |

### Start tenu — actions
| Touche | Action |
|---|---|
| B | mute de la piste choisie |
| X | solo (un second appui remet tout) |
| A | tout démuter |
| Y | resynchronise toutes les pistes |
| Haut / Bas | BPM (60 … 220) |
| Gauche / Droite | motif préprogrammé, appliqué **au début du prochain motif** de la piste (en jaune: `>NOM`) |
| L1 / R1 | **vitesse** de la piste: /4 · /2 · x1 · x2 · x4 |
| **L2 / R2** | **rush en direct**: snare (L2) / kick (R2), calé sur le tempo |
| Start seul (tap) | lecture / stop |

### Pages
- **RHYTHM / RANDOM** (Select tap, ou Select + Menu): voir §4. A, Select ou Menu referment; **Start** ouvre SETTINGS.
- **SETTINGS** (Start + Menu, ou Start depuis la page RANDOM): STICK RESPONSE (0–400 ms de lissage), VIDEO STYLE (ORIGINAL / TV / MIX), STICK HOLD (ON/OFF), SIDECHAIN %, COMPRESSOR %, LED RING. La ligne **LAST BUTTON** affiche le nom du dernier bouton pressé: c'est l'outil pour vérifier la correspondance des boutons. Menu ou Start referment.
- **Aide**: Menu.

---

## 3. Les pistes et les sons

Chaque piste: des sons synthétisés (5 à 22) (+ tes WAV dans `banks/<piste>/`, jusqu'à 24 par piste, ≤ 4 s), longueur 4–16 pas, vitesse /4…x4, **grille** G1…G16, **volume**, **filtre ladder** (cutoff + résonance), mute.

| Piste | Rôle | Sons | Grille de départ |
|---|---|---|---|
| KICK | grosse caisse (**HOUSE par défaut, 4/4**) | HARDCORE, GABBER, DOOM, CRUSH, PUNCH, TRANCE, **HOUSE**, BERLIN, RUMBLE (9) | G4 |
| CLICK | mini clics tonals (charley) | TICK, ZAP, WOOD, PING, POP (une octave plus bas, sans bruit blanc) | G4 |
| GLITCH | mini glitches numériques | ZIP, DROP, BUZZ, TICK RUSH, MICRO LOOP | **G16** (rush) |
| SLICE | **sons lo-fi techno** (échantillonnage réduit + bit crush + filtre sourd): 2 stabs + 20 sons; accent = une quinte plus haut | STAB MINOR, STAB RAVE, DUB CHORD, DUB ECHO, LOFI KEYS, RHODES CHORD, ACID BLIP, ACID STAB, BLEEP UP, BLEEP DOWN, BASS PLUCK, CLAVE, TOM LOFI, METAL PING, INDUSTRIAL HIT, STRING STAB, ORGAN CHORD, PAD SWELL, ARP BLIP, ZAP LOFI, VINYL POP, DUB SIREN (22) | **G16** (rush) |
| SUB | gros sub saturé, notes de la gamme | SINE, 808, REESE, FOLD, GROWL | G4 |

Filtres au départ (ladder 24 dB, pôles au cutoff): KICK ouvert, CLICK 3,2 kHz, GLITCH 2,8 kHz, SLICE 6 kHz, SUB 380 Hz.
Dynamique: **sidechain** (le kick fait pomper SUB, un peu CLICK/GLITCH/SLICE) et **compresseur maître**, réglables dans SETTINGS.
Les **rafales de batterie** du moteur (snare / kick / toms) appartiennent à la piste qui les déclenche (stick, roll, glitch visuel; le petit fill de toutes les 2 mesures appartient à KICK): son mute et son volume s'appliquent.

WAV utilisateur: ajoute-les dans `glitchpop/banks/kick|click|glitch|slice|sub/` sur la console.

---

## 4. Séquenceur, grille et random

**Cellules**: une mesure = 64 cellules (16 pas × 4). Une piste de longueur L pas boucle sur L×4 cellules. Valeurs: 0 vide, 1 normal, 2 accent; SUB: 1…17 codes historiques (0…+9, -1…-5, -7, +12), 18…54 = -12…+24 demi-tons.

**Grille par piste (G)**: nombre de divisions par temps — G1 noires, G2 croches, G4 doubles (1/16), G8, G16 (1/64). Elle règle le déplacement du curseur et la finesse que le générateur peut utiliser. Une grille plus grosse **recale** les coups hors grille (Y annule en édition). Les rushes ne sont générés que sur G8/G16 fins.

**Longueurs et vitesses en rapports de 4** (polymétrie): longueurs 4/8/12/16, vitesses /4 /2 x1 x2 x4. Avec POLYMETER = RATIOS, le random donne à chaque piste (sauf KICK, qui reste l'ancre 16 × x1) une combinaison typique: les cycles se réalignent après 1 à 3 mesures. Un motif plus court que 16 pas **condense** le gabarit du style dans sa longueur.

**Page RHYTHM / RANDOM** (L1/R1 change de piste; haut/bas choisit la ligne; gauche/droite change; **B** = nouvelle tune sur les 5 pistes, **Y** = nouvelle ligne, **X** = mutation):
- STYLE: TWO-STEP · ROLLER · JUNGLE (amen) · TECHSTEP · NEURO · HALFTIME · **HOUSE 4/4** (le kick du générateur est aussi en 4/4 dans ~40 % des lignes, quel que soit le style) — un gabarit de 16 pas par piste (kick, charley, glitch, snare/slice, placement du sub).
- DENSITY (100 = tous les temps du style + notes fantômes, le plus intense), ACCENT %, **RUSH %** (quantité de rushes et de coups fins), OCTAVES / ROOT / SCALE (pour le SUB: MIN, PHRY, HARM, MPEN, DOR, MAJ — idée du générateur TB-3PO de FENTANYL-o3, réécrit), MUTATE %, SCOPE (LINES / LINES+SOUNDS / SOUNDS), POLYMETER.
- Par piste: LENGTH, SPEED, GRID.
- Sur une grille fine, le générateur ajoute des coups **entre** les pas (fantômes, flams, roulements plus serrés en fin de temps) et jusqu'à 3 rushes à forte densité.
- Réglages sauvegardés dans `settings.cfg` (à côté du binaire).

---

## 5. Visuels

- **Fond / stick intégrés**: un **cylindre de 5 anneaux identiques** en haut à droite, qui tourne lentement; l'**anneau du joystick** en est un cerceau extérieur qui tourne avec lui (même blanc, même frange RVB; le stick = un point sur son plan, la destruction de la piste choisie = un arc rouge). La trace 3D du stick et la boucle de geste sont dessinées au centre du cylindre, en blanc. Chaque anneau répond différemment: 0 LOW (le anneau respire avec les graves, gonfle au kick) · 1 MID (ellipse tournante) · 2 HIGH (aiguilles = aigus) · 3 FULL (le waveform pousse l'anneau le long de l'axe) · 4 HITS (ondes de choc sur les coups SLICE/GLITCH + main sur le pas SLICE). Délai **RGB**: rouge direct, vert ~80 ms, bleu ~160 ms.
- **Incidents par piste** (à chaque coup, en 3D dans le cylindre): KICK = ondes de choc + secousse de caméra · CLICK = étincelles · GLITCH = arcs déchirés en RVB · SLICE = un plan qui traverse l'axe · SUB = onde profonde qui étire le cylindre. Les anneaux sont modulés en profondeur (proche = brillant et épais).
- **Glitch d'écran**: chaque action injecte de l'énergie (déchirures, séparation RVB, bandes pleine largeur, bandes inversées, tracking, balayage…) avec des flashs rouge / vert / blanc; chaque glitch visuel déclenche aussi une rafale de batterie. Styles ORIGINAL / TV / MIX (SETTINGS). Qualité adaptative (`glq`).
- Secousse de basse et flash photo sur les kicks forts. **Style**: noir pur, blanc et gris à fort contraste, un seul accent rouge signal (tête de lecture, valeurs modifiées, piste muette); piste choisie = étiquette inversée. **Police**: DIN Condensed Bold en majuscules (deux tailles, proportionnelle), `src/font3.h` (généré avec PIL à partir de la police système de macOS, à régénérer si on change de police).
- **Par piste**: une barre fine sous chaque piste montre sa destruction; « DESTR » et l'anneau du stick montrent celle de la piste choisie.
- **Anneau LED**: le lobe suit le stick, couleur = destruction, pulsation = temps.
- Tracé 3D du geste enregistré (rotation lente) et trace vivante du stick.

---

## 6. Installation, build, déploiement

Dossier du projet :
```
src/main.c    interface, entrées, visuels, pages, LED, rendu hors ligne et captures de test
src/engine.c  moteur audio: séquenceur par piste, voix, filtres ladder, sidechain, compresseur, stutter, rafales, générateur
src/synth.c   banques synthétisées + chargement des WAV
src/gfx.c     graphisme logiciel + police DIN Condensed (font3.h); `hsl()` y est réduit au blanc/gris + accent rouge
src/st.h      constantes, structure Eng partagée (UI ↔ audio), API
Makefile      all · test · shot · arm64 · clean
dist/         sauvegardes locales (hors dépôt git)
```
```bash
make            # bureau (macOS/Linux, SDL2)
make test       # rendu audio hors ligne 24 s: crête, rms, NaN
make arm64      # via Docker (voir la commande tar ci-dessous si le montage du Bureau est refusé)
```
Build arm64 + déploiement (clé par fichier, pas de mot de passe):
```bash
KEY=~/.ssh/id_ed25519_40xxv
tar c src Makefile | docker run -i --rm --platform linux/arm64 debian:bookworm-slim sh -c \
 "mkdir /w && cd /w && tar x && apt-get update -qq && apt-get install -y -qq build-essential libsdl2-dev >/dev/null && make OUT=out/stutter >&2 && tar c -C out stutter" | tar x -C build-arm64
ssh -i $KEY root@h700.local 'pkill -x stutter'
scp -i $KEY build-arm64/stutter root@h700.local:/storage/roms/ports/glitchpop/stutter
ssh -i $KEY root@h700.local '. /etc/profile; cd /storage/roms/ports/glitchpop && (WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/var/run/0-runtime-dir nohup ./stutter --fullscreen > log.txt 2>&1 < /dev/null &)'
```
⚠ zsh: ne pas mettre `-i $KEY` dans une variable (pas de découpage des mots); écrire `-i $KEY` en clair. Sur la console: binaire `/storage/roms/ports/glitchpop/stutter`, banques `…/glitchpop/banks/`, lanceur `/storage/roms/ports/GLITCH-POP.sh` (menu Ports). Si le nom ne se met pas à jour dans le menu: `systemctl restart essway`. Machine: `h700.local` (vu en 10.0.0.77), ROCKNIX, Wayland.

**Piège rencontré**: le volume **Master** de la console était à **0 %** (`amixer sget Master`): pas de son, alors que l'appli tournait. À vérifier en premier si « je n'entends rien ».

Intro de 3 s (cadre, repères, mot ED SATURA, ligne de progression; un bouton la saute; la tune démarre à la fin). Un fichier **`logo.bmp`** à côté du binaire remplace le mot. Options de lancement: `--nointro`, `--fullscreen`, `--scale N`, `--buf N`, `--banks DIR`, `--nosound`, `--noled`, `--render out.wav --secs N`, `--shot out.bmp`.
Clavier (bureau): Z X C V = B A X Y · Q E = L1 R1 · 1 2 = L2 R2 · F = L3 · Entrée = Start · Maj droite = Select · Tab = Menu · WASD = croix · flèches = stick.

### Outils de test (variables d'environnement)
`--render`: `T_POLY` (polymétrie), `T_GEN` (imprime les motifs générés), `T_FULL` (densité 100 sur tous les styles), `T_MAX=<style>`, `T_KICK=<n>` (un seul kick, pour l'analyse), `T_MUTE` (tout en mute: doit être silencieux), `T_PG` (polymétrie du générateur).
`--shot`: `SHOTG=<énergie>`, `SHOTVFX`, `SHOTREC`, `SHOTFLASH`, `SHOTEDIT=<couche 1|2|4|5>`, `SHOTHELP`, `SHOTSET`, `SHOTRAND`, `SHOTGRID`, `SHOTHIST` (24 images pour l'historique du fond), `SHOTTIME` (temps de dessin).

---

## 7. État au 2026-11-29

**Vérifié hors ligne seulement** (rendu WAV: crête ≈ 0,70, pas de NaN; captures d'écran; analyses spectrales). Je n'ai **jamais entendu ni vu** la console. Retours de l'utilisateur sur l'appareil: la rotation 3D du geste est « excellente »; le clic du stick enregistre; l'enregistrement et le quit ont été utilisés.

**Non vérifié sur l'appareil / à surveiller** (le moteur par piste — un tampon de stutter, une chaîne de destruction et une vitesse de bande par piste — est récent: écouter en priorité l'indépendance des pistes, la charge CPU avec 5 pistes, et les nouveaux sons SLICE)
1. **Correspondance des boutons**: A / B réglés (voir l'avertissement en tête). Mapping de la console (`gamecontrollerdb.txt`): a:b1, b:b0, x:b3, y:b2, back:b8, guide:b10, start:b9, L3:b11, L2/R2 = b6/b7.
2. **Menu** (bouton guide/mode) peut être intercepté par ROCKNIX: c'est pourquoi la page RANDOM s'ouvre aussi par **tap sur Select**, et SETTINGS aussi depuis la page RANDOM (Start).
3. **L2 / R2** (effets, filtre, rushes): jamais confirmés sur l'appareil.
4. **Performance**: le fond ~1–3 ms sur Mac; sur la console non mesuré (qualité adaptative `glq`). Le tunnel/cylindre et les 5 anneaux sont lourds en lignes.
5. **Sons**: le filtre ladder, le sidechain, le compresseur, les nouveaux kicks et SLICE n'ont pas été écoutés. HOUSE est un peu plus faible que les autres kicks.
6. **Volume système à 0 %** (voir plus haut).
7. « **Grid de 128** »: l'utilisateur a mentionné 128; la grille actuelle est **64** cellules/mesure. À clarifier (128 = 1/128 ?).
8. BPM sur des valeurs fixes (rapports) : proposé, non fait.

**Historique des demandes (jalons)**: sons interchangeables CLICK/GLITCH/SUB → destruction audio + visuelle, glitch TV et ORIGINAL, flash photo → enregistreur de geste (L3) → séquenceur live à couches (Select/Start/L2/R2) → 5 pistes → générateur DnB par styles → filtres ladder, sidechain, compresseur → grille 1/64 par piste + rushes → rapports de 4 (polymétrie) → cylindre de 5 anneaux (RGB delay) en haut à droite → page RHYTHM / RANDOM.

---

## 8. Pistes pour la prochaine session

- Valider avec l'utilisateur, **sur la console**, les boutons (LAST BUTTON), L2/R2, Menu, le son (volume système) et la fluidité.
- Écouter / régler: gains de pistes, filtres de départ, sidechain, compresseur, kicks (HOUSE), SLICE à +40 %.
- Mixer live: niveaux (vu-mètre par piste), scènes (mémoriser / rappeler 4 tunes), transitions (filtre + roll sur 1 mesure), « drop » en un bouton.
- Rythme: BPM en rapports fixes, swing, groove par piste, 128 cellules si demandé, plus de styles (liquid, drumfunk, breakcore) et de signatures (3/4, 6/8, 7/8).
- Visuel: ajuster l'amplitude / la taille / la couleur des 5 anneaux; options ON/OFF du fond dans SETTINGS.
- Nettoyage: le code de `main.c` est dense (une ligne = plusieurs actions); le découper en `ui.c` / `input.c` / `vfx.c` serait utile. `eng_pattern_random` est inutilisé.
- Autres projets de l'utilisateur dans `40xxv/` (acid, phatline, release/FENTANYL-o3, …): lecture seule, ne rien en importer sans accord explicite (le générateur TB-3PO a été relu à sa demande).

## Animation : un anneau = une piste
Les 5 anneaux du cylindre sont les 5 pistes (KICK, CLICK, GLITCH, SLICE, SUB, de gauche à droite). Chaque anneau montre : son motif (traits blancs sur l'anneau), sa tête de lecture (rouge si piste sélectionnée), un pic à chaque coup, son volume/mute (intensité), le stick de la piste (glisse l'anneau sur l'axe = Y, l'écrase en ellipse = X, trait + point vers la position), la destruction (arc rouge), reverse (rotation inversée), tape (rotation lente), freeze (un seul trait blanc), roll (arcs brillants). L'anneau de la piste sélectionnée est cerclé de rouge.


Note A / B (2026-12-06) : sur la console, le volume tombait sur A et le mute sur B, à l'inverse de l'écran. La lecture des boutons a été inversée dans `src/main.c` (SDL « a » → `B_A`, SDL « b » → `B_B`) : **B tenu = volume, A = mute**, et toutes les mentions A / B de ce manuel suivent la même règle. X et Y sont inchangés.

## MIDI CLOCK IN (déc. 2026)
SETTINGS (Start+Menu) → ligne **MIDI CLOCK IN** (OFF / ON; affiche WAITING puis LOCKED xxx.x). Repris de midimon (`src/midi.c`, ALSA seq, tout port d'entrée).
- Tempo = horloge externe 24 ppqn (moyenne sur 1 temps, lissée); haut/bas BPM ignorés tant que verrouillé; « EXT PLAY / EXT STOP » en haut à droite.
- Start (FA) = lecture + resync au pas 0; Continue (FB) = lecture; Stop (FC) = arrêt. Si l'horloge disparaît, le dernier tempo est gardé.
- Limite: pas de correction de phase continue (tempo suivi, pas verrouillé tick par tick); Start recale. Non testé avec un vrai appareil.
- Build arm64: `make arm64` (flux tar + libasound2-dev) → build-arm64/stutter. Mac: mode démo (horloge simulée 124 BPM).

## MIDI IN par piste (déc. 2026)
Canaux **1 à 5 = KICK, CLICK, GLITCH, SLICE, SUB** (n'importe quel port d'entrée ALSA, actif en permanence).
- **Note on**: déclenche la piste (vélocité = niveau; ≥ 100 = accent). **SUB**: la note donne la hauteur (do3 = 48 = fondamentale, plage 36–72). Ignoré si la piste est mutée.
- **Note off**: coupe la voix en 60 ms (release court).
- **CC 10**: cutoff du filtre de la piste (80 Hz → 16 kHz, en haut = filtre ouvert).
- **CC 15 / CC 16**: stick X / Y de la piste (64 = centre; CC 16 haut = stick vers le haut). Même effet que le stick (dirty LPF, stutter, hauteur), prioritaire sur le stick physique tant qu'il n'est pas au centre.
Non testé avec un vrai appareil.
