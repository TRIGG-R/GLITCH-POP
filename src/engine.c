/* moteur audio: séquenceur 16 pas, voix, stutter sur le bus, dirty LPF (stick) */
#include "st.h"

Eng E;
#define RN (1 << 16)
#define RMASK (RN - 1)

typedef struct { const Snd *s; double pos; float rate, gain, fi, fo, fod; int act; } Voice;
static Voice V[NTRK][2]; static int vcur[NTRK];
static volatile int hitq[NTRK];
static int bars; static double tclk[NTRK], speed = 1.0, rollBeats; static const double RATE[5] = { 0.25, 0.5, 1.0, 2.0, 4.0 };   /* vitesses de piste: rapports de 2 */
static float semis_tab[17] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, -1, -2, -3, -4, -5, -7, 12 };

/* ---------- motifs ---------- */
typedef struct { const char *name, *s; } Pre;
static const Pre PK[] = { { "FOUR-FLOOR", "1...1...1...1..." }, { "TWO-STEP", "1.........1....." }, { "ROLLING", "1..1......1..1.." }, { "AMEN", "1.1.......11...." },
  { "JUNGLE", "1..1..1...1....." }, { "TECHSTEP", "1.....1.1.1....." }, { "STEPPER", "1..1......1.1..." }, { "BROKEN", "1.1...1.1.1...1." } };
static const Pre PC[] = { { "8THS", "1.1.1.1.1.1.1.1." }, { "16THS", "1111111111111111" }, { "OFFBEAT", "..1...1...1...1." }, { "ACCENT", "2.1.2.1.2.1.2.1." },
  { "SHUFFLE", "1.11.1.11.1.11.1" }, { "SPARSE", "..1...1...1...12" }, { "GATLING", "2121212121212222" }, { "SKIP", "1..1..1.1..1..1." } };
static const Pre PG[] = { { "SCATTER", ".1..1.1..1.1..1." }, { "SKIP", "1..1..1.1..1..1." }, { "OFFBEAT", "..1...1...1...1." }, { "BURST", "....2.......2..." },
  { "SPARSE", "..1...1...1...12" }, { "SHUFFLE", "1.11.1.11.1.11.1" }, { "TRIPLET", "1..1..1..1..1..1" }, { "FILL", "..1.1.1...1.1.11" } };
static const Pre PD[] = { { "TWO-STEP", "....2.......2..." }, { "GHOST", "....2..1....2.1." }, { "AMEN", "....2..1.1..2.1." }, { "ROLL", "....2.......2.11" },
  { "HALF", "........2......." }, { "TOMS", "..1...1...1.2.2." }, { "BREAK", "....2.1.1...2..2" }, { "DENSE", "..1.2.1...1.2.12" } };
static const Pre PS[] = { { "STEP", "0.....0...0.5.3." }, { "ROLLING", "0..0..0.0..0.5.." }, { "ROOT", "0.......0......." }, { "DRIVE", "0.0.0.0.0.0.5.3." },
  { "OFFBEAT", "..0...0...0...0." }, { "WALK", "0..3..5..3..7.5." }, { "NEURO", "0.0..0.3.0..0.5." }, { "HALF", "0...........5..." } };
static const Pre *PRE[NTRK] = { PK, PC, PG, PD, PS };
int eng_pattern_nppresets(int trk) { return 8; }
const char *eng_pattern_name(int trk, int i) { return PRE[trk][i & 7].name; }
static void build_preset(int trk, int i, volatile uint8_t *dst) {
  const char *s = PRE[trk][i & 7].s;
  for (int k = 0; k < NCELL; k++) dst[k] = 0;
  for (int k = 0; k < NSTEP; k++) { char c = s[k]; uint8_t v = 0;
    if (c != '.') { if (trk == TK_SUB) { int code = c >= '0' && c <= '9' ? c - '0' : 0; v = (uint8_t)(code + 1); } else v = (uint8_t)(c - '0'); }
    dst[k * SUBDIV] = v; }
}
void eng_pattern_preset(int trk, int i) { build_preset(trk, i, E.pat[trk]); }
void eng_queue_preset(int trk, int i) { build_preset(trk, i, E.pendpat[trk]); E.pending[trk] = 1; }
void eng_resync(void) { E.resync = 1; }
void eng_pattern_random(int trk) {
  static const uint8_t SN[8] = { 1, 1, 1, 4, 6, 8, 11, 17 };   /* codes: 0,0,0,3,5,7,-2,12 (+1) */
  for (int k = 0; k < NCELL; k++) E.pat[trk][k] = 0;
  for (int k = 0; k < NSTEP; k++) { int r = rand() % 100; uint8_t v = 0;
    switch (trk) {
      case TK_KICK: if (k == 0) v = 1; else if (k % 2 == 0 && r < 22) v = 1; else if (r < 8) v = 1; break;
      case TK_CLICK: if (r < 55) v = (r < 14) ? 2 : 1; break;
      case TK_GLITCH: if (r < 38) v = (r < 10) ? 2 : 1; break;
      case TK_DRUM: if (k == 4 || k == 12) v = 2; else if (r < 24) v = 1; break;
      default: if (k == 0) v = 1; else if (r < 38) v = SN[rand() & 7]; }
    E.pat[trk][k * SUBDIV] = v; }
}

/* ---------- notes SUB: v = 1..17 codes historiques, 18..54 = -12..+24 demi-tons ---------- */
int eng_sub_semis(int v) { if (v <= 0) return 0; if (v <= 10) return v - 1; if (v <= 15) return -(v - 10); if (v == 16) return -7; if (v == 17) return 12; return v - 18 - 12; }
int eng_sub_v(int s) { if (s >= 0 && s <= 9) return s + 1; if (s <= -1 && s >= -5) return 10 - s; if (s == -7) return 16; if (s == 12) return 17; if (s < -12) s = -12; if (s > 24) s = 24; return 18 + s + 12; }

/* ---------- générateur de lignes (idée TB-3PO: densité, accents, gamme, octaves, mutation) ---------- */
static uint32_t grs = 0xC0FFEE11u; static float grnd(void) { grs ^= grs << 13; grs ^= grs >> 17; grs ^= grs << 5; return (grs & 0xFFFFFF) / 16777216.0f; }
static const int8_t GSC[6][7] = { { 0, 2, 3, 5, 7, 8, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 3, 5, 7, 10, 0, 0 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 11 } };
static const int GSL[6] = { 7, 7, 7, 5, 7, 7 };
static int gen_semis(void) {   /* une note de la gamme, dans la tessiture choisie */
  int sc = E.gen_scale < 0 || E.gen_scale > 5 ? 0 : E.gen_scale, deg = (int)(grnd() * GSL[sc]); if (deg >= GSL[sc]) deg = GSL[sc] - 1;
  int oct = (int)(grnd() * (E.gen_octs < 1 ? 1 : E.gen_octs > 3 ? 3 : E.gen_octs)); int root = E.gen_root % 12; if (root > 6) root -= 12;
  int s = root + GSC[sc][deg] + 12 * oct; while (s > 24) s -= 12; return s;
}
/* styles de drum & bass: un gabarit de 16 pas par piste (KICK, CLICK = charley, GLITCH, DRUM = snare, SUB = placement des notes) */
static const char *TPL[7][NTRK] = {
  { "1.........1.....", "1.2.1.2.1.2.1.2.", "......1.......1.", "....2.......2...", "1.......1.1....." },   /* TWO-STEP */
  { "1.1.......1.....", "2111211121112111", "..1...1...1...11", "....2.......2..1", "1..1..1.1..1..1." },   /* ROLLER */
  { "1.1.......11....", "1.1.1.1.1.1.1.11", "..1..1..1..1..1.", "....2..1.1..2.1.", "1.......1......." },   /* JUNGLE (amen) */
  { "1.....1...1.1...", "2.1.2.1.2.1.2.1.", "1..1..1...1.1.1.", "....2.......2..2", "..1...1...1...1." },   /* TECHSTEP */
  { "1.......1.1.....", "1.1.1.1.1.1.1.1.", "1.1..1.1.1..1.1.", "....2.......2...", "1..1..1.1.1..1.." },   /* NEURO */
  { "1.........1.....", "1...1...1...1...", "..1.......1.....", "........2.......", "1.......1......." },   /* HALFTIME */
  { "1...1...1...1...", "..1...1...1...1.", "......1.......1.", "....2.......2...", "..1...1...1...1." } }; /* HOUSE: four on the floor */
static const char *STYLEN[7] = { "TWO-STEP", "ROLLER", "JUNGLE", "TECHSTEP", "NEURO", "HALFTIME", "HOUSE 4/4" };
const char *eng_style_name(int i) { return STYLEN[i < 0 || i > 6 ? 0 : i]; }
static int root_semis(void) { int r = E.gen_root % 12; return r > 6 ? r - 12 : r; }
static uint8_t roll_step(int trk, int i, int len) {   /* valeur d'un pas tiré au sort (0 = vide): le gabarit du style, varié par la densité */
  float d = E.gen_density / 100.0f, ac = E.gen_accent / 100.0f; int st = E.gen_style < 0 || E.gen_style > 6 ? 0 : E.gen_style;
  int ti = len >= 16 ? i : i * 16 / (len < 4 ? 4 : len); char c = ti < 16 ? TPL[st][trk][ti] : '.'; int hit = c != '.';   /* a shorter pattern squeezes the style's bar into its length */
  int essential = (trk == TK_KICK && i == 0) || (trk == TK_DRUM && c == '2') || (trk == TK_SUB && i == 0);
  if (hit) { if (!essential && grnd() > 0.55f + 0.45f * d) return 0; }
  else { float g = trk == TK_KICK ? 0.05f * d : trk == TK_CLICK ? 0.14f * d : trk == TK_GLITCH ? 0.22f * d * d : trk == TK_DRUM ? ((i & 1) ? 0.16f * d : 0.0f) : 0.10f * d;
    if (grnd() >= g) return 0; c = '1'; if (trk == TK_DRUM) return 1; }
  if (trk == TK_SUB) { int s = (i % 4 == 0 && grnd() < 0.6f) ? root_semis() : gen_semis(); if (grnd() < ac * 0.3f) s += 12; while (s > 24) s -= 12; return (uint8_t)eng_sub_v(s); }
  int v = c == '2' ? 2 : 1; if (v == 1 && grnd() < ac * 0.3f) v = 2; return (uint8_t)v;
}
void eng_gen_all(void) {
  for (int t = 0; t < NTRK; t++) { E.len[t] = NSTEP; E.rate_i[t] = 2; E.mute[t] = 0;
    if (E.gen_poly && t != TK_KICK) {   /* polymeter in ratios of 4 (lengths 4/8/12/16 steps, speeds /2 x1 x2): the cycles realign every 1 to 3 bars */
      static const int LN[NTRK][4] = { { 16, 16, 16, 16 }, { 16, 8, 16, 12 }, { 12, 8, 16, 12 }, { 16, 12, 8, 4 }, { 16, 8, 16, 16 } }; static const int RT[NTRK][4] = { { 2, 2, 2, 2 }, { 2, 3, 2, 3 }, { 2, 2, 3, 1 }, { 2, 2, 1, 3 }, { 2, 1, 2, 2 } };
      int pk = (int)(grnd() * 4) & 3; E.len[t] = LN[t][pk]; E.rate_i[t] = RT[t][(pk + (int)(grnd() * 2)) & 3]; }
    eng_gen_new(t);
    if (E.gen_scope != 0) { int n = BANK[t].n; if (n > 0) E.sel[t] = (t == TK_KICK && n > 6 && grnd() < 0.5f) ? 6 : (int)(grnd() * n) % n; } }
}
/* rush: une rafale de coups sur la grille 1/64, à la fin d'un temps (4 cellules = 1/64, 2 = 1/32) */
static int onGrid(int trk, int cell) { int u = E.unit[trk] < 1 ? 1 : E.unit[trk]; return cell % u == 0; }
void eng_quantize(int trk) {
  int u = E.unit[trk] < 1 ? 1 : E.unit[trk]; if (u == 1) return;
  for (int k = 0; k < NCELL; k++) if (E.pat[trk][k] && k % u) { int d = k / u * u; if (!E.pat[trk][d]) E.pat[trk][d] = E.pat[trk][k]; E.pat[trk][k] = 0; }
}
static void put_rush(int trk, int len) {
  if (E.unit[trk] > 2) return;   /* rush: only on a fine grid */
  int beats = len / 4; if (beats < 1) return; int b = (grnd() < 0.5f) ? beats - 1 : (int)(grnd() * beats) % beats, st = b * 4 + 3, shape = (int)(grnd() * 4);
  static const int8_t SHP[4][4] = { { 1, 1, 1, 2 }, { 1, 0, 2, 0 }, { 1, 1, 0, 0 }, { 0, 0, 1, 2 } };
  for (int c = 0; c < SUBDIV; c++) if (SHP[shape][c]) { if (trk == TK_SUB || !onGrid(trk, st * SUBDIV + c)) continue; E.pat[trk][st * SUBDIV + c] = (uint8_t)SHP[shape][c]; }
  if (trk == TK_DRUM && E.gen_density > 60 && grnd() < 0.35f && st > 0) { int s2 = st - 1; for (int c = 0; c < SUBDIV; c++) if (onGrid(trk, s2 * SUBDIV + c) && (c % 2 == 0 || grnd() < 0.5f)) E.pat[trk][s2 * SUBDIV + c] = (uint8_t)(c == 3 ? 2 : 1); }   /* roulement sur 2 pas */
}
/* fine grid (1/64 or 1/32): hits between the 1/16 steps: ghost notes, flams and rolls, thicker at the end of a beat */
static void sub_layer(int trk, int len, float amount) {
  int u = E.unit[trk] < 1 ? 1 : E.unit[trk]; if (u > 2 || trk == TK_SUB) return; float d = E.gen_density / 100.0f;
  static const float SP[NTRK] = { 0.04f, 0.22f, 0.38f, 0.26f, 0.0f };
  for (int k = 0; k < len; k++) { float beatEnd = (k % 4 == 3) ? 2.6f : (k % 2 == 1 ? 1.3f : 0.8f);
    for (int c = 1; c < SUBDIV; c++) { int cell = k * SUBDIV + c; if (!onGrid(trk, cell) || E.pat[trk][cell]) continue;
      if (grnd() < SP[trk] * powf(d, 1.2f) * beatEnd * amount) { int run = 1 + (grnd() < 0.55f ? 1 + (grnd() < 0.5f) : 0); for (int r = 0; r < run && c + r < SUBDIV; r++) if (onGrid(trk, cell + r)) E.pat[trk][cell + r] = (uint8_t)(r == run - 1 && run > 1 ? 2 : 1); c += run - 1; } } }
}
void eng_gen_new(int trk) {
  int len = E.len[trk]; if (len < 2) len = 2; if (len > NSTEP) len = NSTEP; int any = 0; float d = E.gen_density / 100.0f;
  for (int k = 0; k < NCELL; k++) E.pat[trk][k] = 0;
  int ff = trk == TK_KICK && (E.gen_style == 6 || grnd() < 0.4f);   /* the house kick: four on the floor, offered often (always in the HOUSE style) */
  for (int k = 0; k < len; k++) { if (!onGrid(trk, k * SUBDIV)) continue;
    if (ff) { E.pat[trk][k * SUBDIV] = (k % 4 == 0) ? (uint8_t)((k == 0 && grnd() < E.gen_accent / 100.0f * 0.3f) ? 2 : 1) : 0; if (E.pat[trk][k * SUBDIV]) any = 1; continue; }
    E.pat[trk][k * SUBDIV] = roll_step(trk, k, len); if (E.pat[trk][k * SUBDIV]) any = 1; }
  static const float RP[NTRK] = { 0.25f, 0.4f, 0.5f, 0.75f, 0.0f };   /* chances de rush selon la piste, mises à l'échelle par la densité */
  float rm = E.gen_rush / 60.0f;   /* RUSH setting: scales the chance and the amount of fine hits */
  if (grnd() < RP[trk] * (0.3f + 0.7f * d) * rm) put_rush(trk, len);
  if (d > 0.7f && grnd() < RP[trk] * rm) put_rush(trk, len);
  if (d > 0.9f && grnd() < RP[trk] * 0.6f * rm) put_rush(trk, len);
  sub_layer(trk, len, rm);
  if (!any) E.pat[trk][0] = 1;
  E.pending[trk] = 0;
}
void eng_gen_mutate(int trk) {
  int len = E.len[trk]; if (len < 2) len = 2; if (len > NSTEP) len = NSTEP; float pm = E.gen_mut / 100.0f; int any = 0;
  for (int k = 0; k < len; k++) { int c0 = k * SUBDIV; if (onGrid(trk, c0) && grnd() < pm) { uint8_t v = E.pat[trk][c0];
      if (grnd() < 0.5f || trk != TK_SUB) E.pat[trk][c0] = roll_step(trk, k, len);                       /* retirer le pas au sort */
      else if (v) E.pat[trk][c0] = (uint8_t)eng_sub_v(gen_semis()); }                                 /* SUB: nouvelle note */
    for (int c = 1; c < SUBDIV; c++) if (E.pat[trk][c0 + c] && grnd() < pm * 0.6f) E.pat[trk][c0 + c] = 0;   /* les coups de rush s'effacent peu à peu */
    }
  if (trk != TK_SUB && grnd() < pm * 1.2f) put_rush(trk, len);
  sub_layer(trk, len, pm * 0.8f);
  for (int k = 0; k < len * SUBDIV; k++) if (E.pat[trk][k]) any = 1;
  if (!any) E.pat[trk][0] = 1;
  E.pending[trk] = 0;
}

static const float CUT0[NTRK] = { 16000, 3200, 2800, 6000, 380 };   /* kick ouvert, clics et glitches adoucis, SUB profond */
void eng_filter_reset(int t) { E.cut[t] = CUT0[t]; E.res[t] = t == TK_SUB ? 0.25f : 0.12f; }
static float duck, cenv; static float lad[NTRK][2][4], cutS[NTRK], dgS[NTRK] = { 1, 1, 1, 1, 1 };
void eng_init(void) {
  memset(&E, 0, sizeof E); E.gen_density = 70; E.gen_accent = 30; E.gen_octs = 2; E.gen_root = 0; E.gen_scale = 0; E.gen_mut = 25; E.gen_scope = 0; E.gen_style = 0; E.gen_rush = 60; E.sidechain = 55; E.comp = 50; E.bpm = 174; E.master = 0.8f; E.playing = 1; E.step = NSTEP - 1;
  for (int t = 0; t < NTRK; t++) { static const float GN[NTRK] = { 0.95f, 0.5f, 0.55f, 0.75f, 0.9f }; E.gain[t] = GN[t]; E.vol[t] = 1.0f; eng_pattern_preset(t, 0); }
  for (int t = 0; t < NTRK; t++) { E.len[t] = NSTEP; E.rate_i[t] = 2; E.tstep[t] = NCELL - 1; tclk[t] = 1e9; eng_filter_reset(t); { static const int U0[NTRK] = { 4, 4, 1, 1, 4 }; E.unit[t] = U0[t]; } }
  if (BANK[TK_KICK].n > 6) E.sel[TK_KICK] = 6;   /* KICK HOUSE */
  eng_gen_all();   /* kick, clic et SUB sur grille 1/16; glitch et drum sur grille 1/64 (rush) */
  eng_pattern_preset(TK_KICK, 0);   /* the default kick: house, four on the floor */   /* démarre sur une tune de DnB complète */
}
void eng_hitv(int trk, int v) { hitq[trk] = v; }
void eng_hit(int trk) { hitq[trk] = 1; }
/* MIDI: note on/off for a track (channel 1..5 = track 0..4). SUB: the note is the pitch (C3 = 48 = root); the others: velocity >= 100 = accent */
static volatile float hitg[NTRK]; static volatile int relq[NTRK];
void eng_note(int trk, int note, int vel) { if (trk < 0 || trk >= NTRK) return; int v;
  if (trk == TK_SUB) { int sm = note - 48; if (sm < -12) sm = -12; if (sm > 24) sm = 24; v = eng_sub_v(sm); } else v = vel >= 100 ? 2 : 1;
  hitg[trk] = 0.35f + 0.65f * (vel > 127 ? 127 : vel) / 127.0f; hitq[trk] = v; }
void eng_note_off(int trk) { if (trk >= 0 && trk < NTRK) relq[trk] = 1; }

static void trigger(int t, int v) {
  const Bank *b = &BANK[t]; int si = E.sel[t]; if (si < 0 || si >= b->n) return;
  Voice *old = &V[t][vcur[t]]; if (old->act) { old->fod = 1.0f / 200; old->fo = 1; }
  vcur[t] ^= 1; Voice *n = &V[t][vcur[t]]; float rate = 1, gain = E.gain[t] * E.vol[t]; if (hitg[t] > 0) { gain *= hitg[t]; hitg[t] = 0; }
  if (t == TK_KICK) { if (v == 2) gain *= 1.1f; }
  else if (t == TK_CLICK || t == TK_GLITCH) { if (v == 2) { rate = 1.4f; gain *= 1.2f; } }
  else if (t == TK_DRUM) { if (v == 2) rate = 1.498f; else gain *= 0.85f; }   /* SLICE: normal = the sample, accent = a fifth up */
  else { rate = exp2f(eng_sub_semis(v) / 12.0f); }
  if (t == TK_KICK) duck = 1.0f; n->s = &b->s[si]; n->pos = 0; n->rate = rate * b->s[si].rate; n->gain = gain; n->fi = 0; n->fo = 1; n->fod = 0; n->act = 1; E.hitflash[t]++;
}

/* ---------- rafales de batterie (snare roll, kick stutter, tom qui tombe), calées sur le tempo; chaque rafale appartient à une piste ---------- */
static volatile int rq_n, rq_type, rq_trk; static volatile float rq_d0, rq_d1, rq_amp;
static struct { int active, n, k, type, trk; float d0, d1, wait, amp; } rush;
typedef struct { int on, type, trk; float t, tau, f, amp, pl, pr, ph, lp; } Dk; static Dk dk[6];
static uint32_t ars = 0x1234567u; static float arnd(void) { ars ^= ars << 13; ars ^= ars >> 17; ars ^= ars << 5; return (ars & 0xFFFFFF) / 16777216.0f; }
/* type: 0 snare, 1 kick, 2 tom (la hauteur tombe), 3 kick/snare en alternance; d0 -> d1 = subdivisions par temps (4 = double croche). Piste = la piste choisie. */
void eng_rush(int type, int n, float d0, float d1, float amp) { rq_type = type; rq_d0 = d0; rq_d1 = d1; rq_amp = amp; rq_trk = E.curtrk; rq_n = n; }
static void rush_start(int type, int n, float d0, float d1, float amp, int trk) { rush.active = 1; rush.type = type; rush.n = n; rush.k = 0; rush.d0 = d0; rush.d1 = d1; rush.wait = 0; rush.amp = amp; rush.trk = trk; }
static void dk_hit(int type, float interval, float amp, float ftom, int trk) {
  int s = 0; for (int i = 0; i < 6; i++) { if (!dk[i].on) { s = i; break; } if (dk[i].t > dk[s].t) s = i; }
  Dk *d = &dk[s]; d->on = 1; d->type = type; d->trk = trk; d->t = 0; d->ph = 0; d->lp = 0; d->amp = amp; d->f = ftom; float tau = interval / SR * 1.4f; d->tau = tau < 0.008f ? 0.008f : tau > 0.05f ? 0.05f : tau;
  float pn = (arnd() - 0.5f) * 0.3f; d->pl = 0.85f - pn; d->pr = 0.85f + pn;
}
static inline float fold_(float x) { return sinf(x * 1.5707963f); }

/* chaque piste a son propre effet de stick: stutter, hauteur, destruction, freeze / tape-stop / roll / reverse, tampon et vitesse de bande */
typedef struct { float Ds, holdL, holdR, hacc, rmph, sm, curL, prs, speed, rollBeats; int on, anchor, wr; double phase; } TS;
static TS ts[NTRK];
static float ringL[NTRK][RN], ringR[NTRK][RN]; static float dlp[NTRK][2][4];   /* dirty LPF state per track */
float eng_dirty_fc(float Ds) { return 14000.0f * powf(120.0f / 14000.0f, powf(Ds, 0.85f)); }

void eng_audio(float *out, int frames) {
  static float dcxL, dcyL, dcxR, dcyR; static int scopeCnt; float pk = 0;
  const float beatF = SR * 60.0f / E.bpm, stepLen = beatF / 4;
  static int inited; if (!inited) { inited = 1; for (int t = 0; t < NTRK; t++) { ts[t].hacc = 1; ts[t].curL = 4000; ts[t].prs = 1; ts[t].speed = 1; } }
  if (E.resync) { for (int t = 0; t < NTRK; t++) { E.tstep[t] = E.len[t] * SUBDIV - 1; tclk[t] = 1e9; } E.resync = 0; }
  for (int t = 0; t < NTRK; t++) if (hitq[t]) { int v = hitq[t]; hitq[t] = 0; trigger(t, v); }
  for (int t = 0; t < NTRK; t++) if (relq[t]) { relq[t] = 0; Voice *o = &V[t][vcur[t]]; if (o->act) { o->fod = 1.0f / (0.06f * SR); if (o->fo > 1) o->fo = 1; } }   /* MIDI note off: 60 ms release */

  /* paramètres du stick de chaque piste (une fois par bloc) */
  int want[NTRK], rev[NTRK]; float Dt[NTRK], sliceB[NTRK], prate[NTRK], targetL[NTRK], lvb[NTRK];
  for (int t = 0; t < NTRK; t++) {
    float sx = E.tsx[t], sy = E.tsy[t], r = hypotf(sx, sy); if (r > 1) { sx /= r; sy /= r; r = 1; }
    int fz = E.tfreeze[t], rv = E.treverse[t], rl = E.troll[t];
    want[t] = r > 0.12f || fz || rv;
    float rr = r > 0.12f ? (r - 0.12f) / 0.88f : 0; Dt[t] = powf(rr, 1.1f); if (fz && Dt[t] < 0.2f) Dt[t] = 0.2f;
    float xx = r > 0.12f ? sx : 0, yy = r > 0.12f ? sy : 0, e = xx < 0 ? 3 + 3 * xx : 3 + 8 * xx;
    if (rl) ts[t].rollBeats += (float)frames / beatF; else ts[t].rollBeats = 0;
    if (rl) e += fminf(1, ts[t].rollBeats / 4.0f) * 4;
    if (e > 11.5f) e = 11.5f;
    float snp = e < 8 ? 1 : e > 9.5f ? 0 : (9.5f - e) / 1.5f; e = e + (roundf(e) - e) * snp;
    sliceB[t] = 2.0f * exp2f(-e); float semis = yy < 0 ? -yy * 12 : -yy * 24; rev[t] = rv || yy > 0.9f;
    prate[t] = exp2f(semis / 12.0f); float tl_ = sliceB[t] * beatF; if (tl_ < 24) tl_ = 24; if (tl_ > RN * 0.7f) tl_ = RN * 0.7f; targetL[t] = tl_;
    float bits = 16 - powf(ts[t].Ds, 0.8f) * 13; lvb[t] = exp2f(bits - 1);
    if (t == E.curtrk) { E.slice_beats = sliceB[t]; E.semis = semis; E.stut_on = ts[t].on; }
  }
  if (rq_n) { rush_start(rq_type, rq_n, rq_d0, rq_d1, rq_amp, rq_trk); rq_n = 0; }
  for (int t = 0; t < NTRK && !rush.active; t++) {
    if (E.troll[t]) rush_start(0, 16, 4, 40, 0.6f, t);                                      /* roll: snare roll qui accélère, sur cette piste */
    else if (ts[t].on && ts[t].Ds > 0.12f && arnd() < 0.035f * ts[t].Ds) { float r = arnd(); int ty = r < 0.4f ? 0 : r < 0.65f ? 1 : r < 0.8f ? 2 : 3;
      rush_start(ty, 8 + (int)(arnd() * 14), arnd() < 0.5f ? 4 : 8, ty == 1 ? 12 : 24 + arnd() * 24, 0.5f + 0.35f * ts[t].Ds, t); } }

  for (int i = 0; i < frames; i++) {
    /* temps: le tape stop et le séquenceur de chaque piste */
    for (int t = 0; t < NTRK; t++) { float st = E.ttape[t] ? 0.0f : 1.0f; TS *s = &ts[t]; s->speed += (st - s->speed) * (st < s->speed ? 0.00012f : 0.0003f); if (s->speed < 0.002f && st == 0) s->speed = 0.002f; }
    if (E.playing) for (int t = 0; t < NTRK; t++) {   /* chaque piste a sa longueur et sa vitesse */
      tclk[t] += ts[t].speed; double sl = (stepLen / SUBDIV) / RATE[E.rate_i[t]];   /* une cellule = 1/64 */ if (tclk[t] < sl) continue; tclk[t] -= sl; if (tclk[t] > sl) tclk[t] = 0;
      int ln = E.len[t]; if (ln < 2) ln = 2; if (ln > NSTEP) ln = NSTEP; int st = (E.tstep[t] + 1) % (ln * SUBDIV); E.tstep[t] = st; if (t == 0) { E.step = st / SUBDIV; if (st == 0) bars++; }
      if (t == TK_KICK && !rush.active && bars % 2 == 1 && st == ln * SUBDIV - 4 * SUBDIV) { float r = arnd(); rush_start(r < 0.5f ? 0 : r < 0.75f ? 2 : 3, 6 + (int)(arnd() * 6), 4, 16 + arnd() * 16, 0.5f, TK_KICK); }   /* petit fill de batterie toutes les 2 mesures */
      if (st == 0 && E.pending[t]) { for (int k = 0; k < NCELL; k++) E.pat[t][k] = E.pendpat[t][k]; E.pending[t] = 0; }
      int v = E.pat[t][st]; if (v && !E.mute[t]) trigger(t, v); }
    /* la rafale de batterie en cours: ses coups sont rangés par piste */
    float rbL[NTRK] = { 0 }, rbR[NTRK] = { 0 };
    if (rush.active && --rush.wait <= 0) { float fr = (float)rush.k / rush.n, div = rush.d0 * powf(rush.d1 / rush.d0, fr), itv = beatF / div; int ty = rush.type;
      float ft = 260.0f * powf(0.45f, fr); if (ty == 3) ty = (rush.k & 1) ? 0 : 1; dk_hit(ty, itv, rush.amp * (0.75f + 0.25f * arnd()), ft, rush.trk);
      rush.k++; if (rush.k >= rush.n) rush.active = 0; else rush.wait = itv; }
    for (int q = 0; q < 6; q++) { Dk *d = &dk[q]; if (!d->on) continue; float s = 0, t = d->t;
      if (d->type == 0) { d->ph += TAU * (190 + 70 * expf(-t / 0.012f)) / SR; d->lp += 0.3f * ((arnd() * 2 - 1) - d->lp); s = sinf(d->ph) * expf(-t / (d->tau * 0.9f)) * 0.75f + d->lp * expf(-t / (d->tau * 0.7f)) * 0.28f; }
      else if (d->type == 1) { d->ph += TAU * (48 + 130 * expf(-t / 0.018f)) / SR; s = tanhf(sinf(d->ph) * 1.7f) * expf(-t / (d->tau * 1.3f)); }
      else { d->ph += TAU * d->f * (1 + 0.5f * expf(-t / 0.015f)) / SR; s = sinf(d->ph) * expf(-t / (d->tau * 1.2f)); }
      float rg = E.mute[d->trk] ? 0.0f : E.vol[d->trk];   /* a rush belongs to its track: its mute and volume apply */ rbL[d->trk] += s * d->amp * d->pl * rg; rbR[d->trk] += s * d->amp * d->pr * rg; d->t += 1.0f / SR; if (d->t > 6 * d->tau || d->t > 0.2f) d->on = 0; }

    float tsv[NTRK]; float ml = 0, mr = 0, maxDs = 0; duck *= 0.99978f; float scA = E.sidechain / 100.0f;
    static const float SCW[NTRK] = { 0.0f, 0.35f, 0.35f, 0.25f, 1.0f };
    for (int t = 0; t < NTRK; t++) { TS *s = &ts[t]; float al = 0, ar = 0;
      /* voix de la piste, filtre ladder, pompage du kick */
      for (int k = 0; k < 2; k++) { Voice *v = &V[t][k]; if (!v->act) continue;
        int ix = (int)v->pos; if (ix + 1 >= v->s->n) { v->act = 0; continue; } float fr = (float)(v->pos - ix); const float *d = v->s->d + 2 * ix;
        float a = v->gain * v->fi * v->fo; if (v->fi < 1) v->fi += 1.0f / 24; if (v->fod > 0) { v->fo -= v->fod; if (v->fo <= 0) { v->act = 0; continue; } }
        al += (d[0] + (d[2] - d[0]) * fr) * a; ar += (d[1] + (d[3] - d[1]) * fr) * a; v->pos += v->rate * s->speed; }
      float fc = E.cut[t]; if (fc > 11000) fc = 11000; if (fc < 60) fc = 60; cutS[t] += (fc - cutS[t]) * 0.0015f;
      if (E.cut[t] >= 8000.0f) { for (int c = 0; c < 2; c++) for (int p = 0; p < 4; p++) lad[t][c][p] = 0; }   /* ouvert: pas de filtre */
      else {   /* filtre en échelle (ladder) 24 dB/oct: 4 pôles en cascade, rétroaction résonante saturée */
        float fp = fminf(cutS[t], 9000.0f), g = 1.0f - expf(-6.2831853f * fp / SR), k = 4.0f * E.res[t], mk = 1.0f + 0.5f * k; float in[2] = { al, ar }, o[2];
        for (int c = 0; c < 2; c++) { float *sl = lad[t][c]; float u = tanhf(in[c] * mk - k * sl[3]); sl[0] += g * (u - sl[0]); sl[1] += g * (sl[0] - sl[1]); sl[2] += g * (sl[1] - sl[2]); sl[3] += g * (sl[2] - sl[3]);
          if (!(fabsf(sl[3]) < 16) || !(fabsf(sl[0]) < 16)) { sl[0] = sl[1] = sl[2] = sl[3] = 0; } o[c] = sl[3]; }
        al = o[0]; ar = o[1]; }
      float dg = 1.0f - scA * SCW[t] * duck; dgS[t] += (dg - dgS[t]) * 0.02f; al *= dgS[t]; ar *= dgS[t];
      /* stutter de la piste */
      float tl = al, tr = ar;
      if (want[t] && !s->on) { s->on = 1; s->anchor = s->wr; s->phase = rev[t] ? targetL[t] - 1 : 0; s->curL = targetL[t]; s->sm = 0; }
      if (!want[t] && s->on && s->sm <= 0.001f) s->on = 0;
      if (s->on) {
        s->sm += ((want[t] ? 1.0f : 0.0f) - s->sm) * (want[t] ? 0.02f : 0.01f);
        s->prs += (prate[t] - s->prs) * 0.004f; s->phase += rev[t] ? -s->prs : s->prs;   /* pitch lisse, sans marches entre les blocs */
        if (s->phase >= s->curL) { s->phase -= s->curL; s->curL = targetL[t]; if (s->phase >= s->curL) s->phase = 0; } else if (s->phase < 0) { s->curL = targetL[t]; s->phase += s->curL; if (s->phase < 0) s->phase = s->curL - 1; }
        double p = s->anchor - s->curL + s->phase; int ix = (int)floor(p); float fr = (float)(p - ix);
        float sl_ = ringL[t][ix & RMASK] + (ringL[t][(ix + 1) & RMASK] - ringL[t][ix & RMASK]) * fr, sr_ = ringR[t][ix & RMASK] + (ringR[t][(ix + 1) & RMASK] - ringR[t][ix & RMASK]) * fr;
        float edge = fminf(s->curL * 0.25f, 96.0f - 90.0f * s->Ds), env = fminf(1.0f, fminf((float)s->phase / edge, ((float)s->curL - (float)s->phase) / edge)); if (env < 0) env = 0;
        tl = al * (1 - s->sm) + sl_ * env * s->sm; tr = ar * (1 - s->sm) + sr_ * env * s->sm;
      } else { ringL[t][s->wr & RMASK] = al; ringR[t][s->wr & RMASK] = ar; s->wr++; s->sm = 0; }
      tl += rbL[t]; tr += rbR[t];   /* les coups de rush de cette piste, avant sa destruction */
      /* destruction de la piste */
      s->Ds += (Dt[t] - s->Ds) * (Dt[t] > s->Ds ? 0.004f : 0.0008f); float Ds = s->Ds; if (Ds > maxDs) maxDs = Ds;
      float xl = tl, xr = tr;
      if (Ds > 0.004f) {   /* dirty LPF: the stick radius closes the cutoff (14 kHz -> ~120 Hz); driven, resonant, saturated inside the feedback loop */
        float fp = eng_dirty_fc(Ds), g = 1.0f - expf(-6.2831853f * fp / SR), k = 3.2f * powf(Ds, 0.6f), drv = 1.0f + Ds * 5.0f, mk = 1.0f + 0.5f * k, w = fminf(1.0f, Ds / 0.05f), cmp = 1.0f / (1.0f + Ds * 1.4f);
        float in[2] = { xl, xr }, o[2];
        for (int c = 0; c < 2; c++) { float *sl = dlp[t][c]; float u = tanhf(in[c] * drv * mk - k * sl[3]); sl[0] += g * (u - sl[0]); sl[1] += g * (sl[0] - sl[1]); sl[2] += g * (sl[1] - sl[2]); sl[3] += g * (sl[2] - sl[3]);
          if (!(fabsf(sl[3]) < 16) || !(fabsf(sl[0]) < 16)) { sl[0] = sl[1] = sl[2] = sl[3] = 0; } o[c] = in[c] + (sl[3] * cmp * 1.6f - in[c]) * w; }
        xl = o[0]; xr = o[1]; }
      else { for (int c = 0; c < 2; c++) for (int p = 0; p < 4; p++) dlp[t][c][p] = 0; }
      tsv[t] = (xl + xr) * 0.5f; ml += xl; mr += xr; }
    float xl = ml, xr = mr;
    { float lv2 = fmaxf(fabsf(xl), fabsf(xr)); cenv += (lv2 > cenv ? 0.015f : 0.0003f) * (lv2 - cenv); float ca = E.comp / 100.0f;   /* compresseur maître */
      if (ca > 0.001f) { float thr = 0.35f, g = cenv > thr ? (thr + (cenv - thr) * 0.28f) / cenv : 1.0f; g = (1 + ca * (g - 1)) * (1 + 0.5f * ca); xl *= g; xr *= g; } }
    float ol = tanhf(xl * 1.1f) * 0.9f, orr = tanhf(xr * 1.1f) * 0.9f; float gm = E.master * (1 - 0.25f * maxDs);
    /* filtre anti-continu */
    float yl = ol - dcxL + 0.995f * dcyL; dcxL = ol; dcyL = yl; float yr = orr - dcxR + 0.995f * dcyR; dcxR = orr; dcyR = yr;
    float fl = tanhf(yl) * gm, fr2 = tanhf(yr) * gm; if (fl != fl) fl = 0; if (fr2 != fr2) fr2 = 0;
    out[2 * i] = fl; out[2 * i + 1] = fr2; float a = fabsf(fl); if (a > pk) pk = a; a = fabsf(fr2); if (a > pk) pk = a;
    if (++scopeCnt >= 4) { scopeCnt = 0; E.scope[E.scope_w & 1023] = (fl + fr2) * 0.5f; for (int t = 0; t < NTRK; t++) E.tscope[t][E.scope_w & 511] = tsv[t]; E.scope_w = (E.scope_w + 1) & 1023; }
  }
  { float mx = 0; for (int t = 0; t < NTRK; t++) { E.tds[t] = ts[t].Ds; if (ts[t].Ds > mx) mx = ts[t].Ds; } E.level = pk; E.destr = mx; }
}
