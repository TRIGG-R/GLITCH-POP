/* GLITCH-POP — shell: fenêtre, entrées, interface, anneau LED, rendu hors ligne */
#include "st.h"
#include "midi.h"
#ifdef __linux__
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

static int cur = 0;                 /* piste sélectionnée */
static float liveMag, stickAct;     /* the white glitch lines appear only while the stick is moved */
static int preset[NTRK] = { 0, 0, 0, 0, 0 };
static char lastbtn[24] = "-";
static uint32_t rngs = 12345; static float frnd(void) { rngs = rngs * 1664525u + 1013904223u; return (rngs >> 8) / 16777216.0f; }
static const float TRK_HUE[NTRK] = { 18, 190, 52, 335, 275 };

/* ---------- anneau LED (8 LED RVB, paquet série /dev/ttyS2) ---------- */
#define LED_PWR "/sys/class/leds/rgb:kbd_backlight/brightness"
static int led_fd = -1, led_ready, led_off; static uint8_t led_last[51]; static double led_t;
static void led_init(void) {
  led_ready = 1;
#ifdef __linux__
  if (system("/usr/bin/analog_sticks_ledcontrol 128 0 0 0 0 0 0 >/dev/null 2>&1")) { }
  FILE *f = fopen(LED_PWR, "w"); if (f) { fputs("1", f); fclose(f); }
  led_fd = open("/dev/ttyS2", O_WRONLY | O_NOCTTY);
  if (led_fd >= 0) { struct termios t; tcgetattr(led_fd, &t); cfmakeraw(&t); cfsetospeed(&t, B115200); cfsetispeed(&t, B115200); t.c_cflag |= CLOCAL | CS8; tcsetattr(led_fd, TCSANOW, &t); }
#endif
}
static void led_send(const uint8_t rgb[8][3], int bri) {
  uint8_t pk[51]; memset(pk, 0, sizeof pk); pk[0] = 1; pk[1] = (uint8_t)bri; int sum = pk[0] + pk[1];
  for (int i = 0; i < 8; i++) for (int c = 0; c < 3; c++) { pk[2 + i * 3 + c] = rgb[i][c]; sum += rgb[i][c]; }
  pk[50] = (uint8_t)(sum & 255);
#ifdef __linux__
  if (led_fd >= 0 && memcmp(pk, led_last, 51)) { if (write(led_fd, pk, 51) == 51) memcpy(led_last, pk, 51); }
#endif
}
/* LED j: angle horaire depuis le haut = TAU*(0.5-j)/8 (mesuré sur la machine) */
static void led_update(double now, float beatpulse) {
  if (led_off) return; if (!led_ready) led_init(); if (led_fd < 0) return;
  if (now - led_t < 1.0 / 30) return; led_t = now;
  float sx = E.sx, sy = E.sy, r = hypotf(sx, sy); if (r > 1) r = 1; float th = atan2f(sx, -sy), D = E.destr; uint8_t rgb[8][3];
  for (int j = 0; j < 8; j++) {
    float a = TAU * (0.5f - j) / 8; float d = fabsf(remainderf(a - th, TAU)); float lobe = r > 0.12f ? powf(fmaxf(0, 1 - d / 1.9f), 2.0f) * (0.35f + 0.65f * r) : 0;
    float hue = 190 - 190 * D, v = lobe + beatpulse * 0.35f + (E.step == (j * 2) % 16 ? 0.12f : 0.03f); if (v > 1) v = 1;
    uint32_t c = hsl(hue, 1.0f, 0.5f, 1); rgb[j][0] = (uint8_t)(((c >> 16) & 255) * v); rgb[j][1] = (uint8_t)(((c >> 8) & 255) * v); rgb[j][2] = (uint8_t)((c & 255) * v);
  }
  led_send(rgb, 255);
}
static void led_shutdown(void) { if (led_fd < 0) return; uint8_t z[8][3]; memset(z, 0, sizeof z); led_last[0] = 99; led_send(z, 0); }

/* ---------- interface ---------- */

/* ---------- glitch visuel: chaque action injecte de l'énergie dans un type d'effet; tout s'additionne vers le trash complet ---------- */
enum { GT_TEAR, GT_RGB, GT_BLOCK, GT_INV, GT_NOISE, GT_N };
static float ge[GT_N]; static int glq, vfx; static double vfxT = -9; static float flashE, shakeE;   /* vfx: 0 original, 1 TV, 2 mix */
static const char *VFXN[3] = { "ORIGINAL", "TV", "MIX" };   /* glq: 0 plein, 1 léger, 2 minimal (selon le temps de dessin mesuré) */
static void gl_add(int k, float a) {
  ge[k] += a; if (ge[k] > 2) ge[k] = 2; if (a >= 0.3f) { float f = fminf(1, a * 1.1f); if (f > flashE) flashE = f; shakeE = fminf(1.5f, shakeE + a * 0.8f); }
  /* visual only: no sound from glitch events (sound comes from trigs only) */ }
static void gl_all(float a) { for (int k = 0; k < GT_N; k++) gl_add(k, a); }
static int rndi(int n) { return n > 0 ? (int)(frnd() * n) % n : 0; }
static void corrupt(char *s, float G) { static const char *X = "#%&@$!?/\\|<>*+="; float p = (G - 0.8f) * 0.25f; if (p <= 0) return; for (char *c = s; *c; c++) if (*c != ' ' && frnd() < p) *c = X[rndi(14)]; }
static float Gnow(float D) { float sum = 0; for (int k = 0; k < GT_N; k++) sum += ge[k]; return fminf(1.5f, sum * 0.28f + D * 0.4f); }
static uint32_t A(uint32_t c, int a) { return (c & 0xFFFFFF) | ((uint32_t)a << 24); }
static float scv(float k) { return E.scope[(E.scope_w + (int)k) & 1023]; }
static uint32_t pal(void) { int k = rndi(3); return k == 0 ? rgba(255, 30, 45, 255) : k == 1 ? rgba(30, 255, 90, 255) : rgba(255, 255, 255, 255); }   /* rouge, vert, blanc */
static uint32_t mixpx(uint32_t a, uint32_t b, int k) { int ra = (a >> 16) & 255, ga = (a >> 8) & 255, ba = a & 255, rb = (b >> 16) & 255, gb = (b >> 8) & 255, bb = b & 255;
  return 0xFF000000 | ((ra + (rb - ra) * k / 255) << 16) | ((ga + (gb - ga) * k / 255) << 8) | (ba + (bb - ba) * k / 255); }
/* ---------- style ORIGINAL (première version): déchirures, séparation RVB, blocs déplacés, bandes inversées, mosaïques.
 * Pas de neige ni de balayage: du glitch franc, plus de traînées et de répétitions de tranches. ---------- */
static void post_orig(Gfx *g, float D, int lite) {
  static uint32_t *tmp; if (!tmp) tmp = malloc(SW * SH * 4);
  float sum = 0; for (int k = 0; k < GT_N; k++) sum += ge[k]; float G = fminf(2, sum * 0.42f + D * 0.7f);
  float Gt = fminf(2, ge[GT_TEAR] + 0.5f * G), Gr = fminf(2, ge[GT_RGB] + 0.5f * G), Gb = fminf(2, ge[GT_BLOCK] + 0.5f * G), Gi = fminf(2, ge[GT_INV] + 0.5f * G);
  if (G < 0.05f && Gt < 0.12f && Gr < 0.12f && Gb < 0.12f && Gi < 0.12f) return;
  float sc = lite ? 0.5f : 1; uint32_t *px = g->px; memcpy(tmp, px, SW * SH * 4);
  /* déchirures horizontales (lignes décalées en bandes) */
  int nb = (int)(Gt * 8 * sc); for (int k = 0; k < nb; k++) { int y0 = rndi(SH), hh = 4 + rndi(4 + (int)(16 * Gt)), dx = (int)((frnd() - 0.5f) * 240 * Gt); if (!dx) continue;
    for (int y = y0; y < y0 + hh && y < SH; y++) for (int x = 0; x < SW; x++) { int sx = x - dx; sx = sx < 0 ? sx + SW : sx >= SW ? sx - SW : sx; px[y * SW + x] = tmp[y * SW + sx]; } }
  /* traînées: un pixel étiré vers la droite */
  int ns = 0; for (int k = 0; k < ns; k++) { int y0 = rndi(SH), hh = 1 + rndi(2 + (int)(22 * Gt)), x0 = rndi(SW - 40), len = 40 + rndi(60 + (int)(280 * Gt)); if (x0 + len > SW) len = SW - x0;
    for (int y = y0; y < y0 + hh && y < SH; y++) { uint32_t c = tmp[y * SW + x0]; for (int x = x0; x < x0 + len; x++) px[y * SW + x] = c; } }
  /* séparation RVB par bandes */
  if (Gr > 0.15f && glq < 2) { int nr = Gr > 1.2f ? 1 : (int)(Gr * 3 * sc) + 1; for (int k = 0; k < nr; k++) { int y0 = Gr > 1.2f ? 0 : rndi(SH), hh = Gr > 1.2f ? SH : 6 + rndi(20 + (int)(40 * Gr)), dx = 2 + (int)(Gr * (Gr > 1.2f ? 6 : 12));
      for (int y = y0; y < y0 + hh && y < SH; y++) { uint32_t *row = tmp + y * SW, *o = px + y * SW; for (int x = 0; x < SW; x++) { int xr = x + dx < SW ? x + dx : SW - 1, xb = x - dx > 0 ? x - dx : 0;
          o[x] = 0xFF000000 | (row[xr] & 0xFF0000) | (row[x] & 0x00FF00) | (row[xb] & 0x0000FF); } } } }
  /* bandes déplacées: tranches pleines largeur, ondulées comme un défaut de synchro (plus de rectangles) */
  int nk = (int)(Gb * 2 * sc); for (int k = 0; k < nk; k++) { int h = 10 + rndi(20 + (int)(50 * Gb)), y0 = rndi(SH - h); float am = (4 + frnd() * 26) * Gb, fq = 0.05f + frnd() * 0.1f, ph0 = frnd() * 6;
    for (int y = y0; y < y0 + h; y++) { float w = sinf((float)(y - y0) / h * 3.14159f); int dx = (int)(w * am * sinf((y - y0) * fq * 6 + ph0)) + (int)(w * am * 0.5f); for (int x = 0; x < SW; x++) { int sx = x - dx; sx = sx < 0 ? sx + SW : sx >= SW ? sx - SW : sx; px[y * SW + x] = tmp[y * SW + sx]; } } }
  /* bandes inversées (blanc / négatif), parfois un flash rouge, vert ou blanc */
  if (Gi > 0.25f && stickAct > 0.1f) { int ni = (int)((Gi - 0.2f) * 1.6f * sc) + 1; for (int k = 0; k < ni; k++) { int y0 = rndi(SH), hh = 2 + rndi(2 + (int)(6 * Gi)), x0 = 0, w = SW;
      int col = frnd() < 0.3f; uint32_t c = pal(); for (int y = y0; y < y0 + hh && y < SH; y++) for (int x = x0; x < x0 + w; x++) px[y * SW + x] = col ? mixpx(px[y * SW + x], c, 200) : (px[y * SW + x] ^ 0x00FFFFFF); } }
  /* défilement vertical */
  if (G > 1.2f && frnd() < 0.35f) { int dy = (int)((frnd() - 0.5f) * (G - 1.1f) * 160); if (dy) { memcpy(tmp, px, SW * SH * 4); for (int y = 0; y < SH; y++) { int sy = (y - dy + SH * 4) % SH; memcpy(px + y * SW, tmp + sy * SW, SW * 4); } } }
}

static void post_glitch(Gfx *g, float D) {
  static uint32_t *tmp, *fb; static int fbOn; static float ph, by = -200; if (!tmp) { tmp = malloc(SW * SH * 4); fb = calloc(SW * SH, 4); }
  float G = Gnow(D);
  float Gt = fminf(1.5f, ge[GT_TEAR] * 0.8f + 0.4f * G), Gr = fminf(1.5f, ge[GT_RGB] * 0.8f + 0.4f * G), Gb = fminf(1.5f, ge[GT_BLOCK] * 0.8f + 0.4f * G), Gi = fminf(1.5f, ge[GT_INV] * 0.8f + 0.4f * G);
  if (G < 0.05f && Gt < 0.12f && Gr < 0.12f && Gb < 0.12f && Gi < 0.12f) { if (fbOn) { memset(fb, 0, SW * SH * 4); fbOn = 0; } return; }
  uint32_t *px = g->px; ph += 0.35f + G; memcpy(tmp, px, SW * SH * 4);
  /* 0. le waveform déforme toute l'image: chaque ligne (et colonne) est poussée par le signal */
  if (G > 0.25f && glq < 2) { float amp = G * 16;
    for (int y = 0; y < SH; y++) { int dx = (int)(scv(y * 2.0f) * amp); if (!dx) continue; for (int x = 0; x < SW; x++) { int sx = x - dx; sx = sx < 0 ? sx + SW : sx >= SW ? sx - SW : sx; px[y * SW + x] = tmp[y * SW + sx]; } }
    memcpy(tmp, px, SW * SH * 4);
    if (G > 0.9f && glq < 1) { float amy = (G - 0.7f) * 14; for (int x = 0; x < SW; x++) { int dy = (int)(scv(x * 1.6f) * amy); if (!dy) continue; for (int y = 0; y < SH; y++) { int sy = (y - dy + SH * 4) % SH; px[y * SW + x] = tmp[sy * SW + x]; } } memcpy(tmp, px, SW * SH * 4); } }
  /* 1. tracking VHS: une bande ondulée qui défile */
  if (Gb > 0.12f) { by += 4 + Gb * 14; if (by > SH + 120) by = -120 - rndi(200); float A = Gb * 12; int hb = 70 + (int)(Gb * 100);
    for (int y = (int)by; y < (int)by + hb; y++) { if (y < 0 || y >= SH) continue; float w = sinf((y - by) / hb * 3.14159f); int dx = (int)(w * (sinf(y * 0.23f + ph) * A + (frnd() - 0.5f) * A * 0.6f));
      for (int x = 0; x < SW; x++) { int sx = x - dx; sx = sx < 0 ? sx + SW : sx >= SW ? sx - SW : sx; px[y * SW + x] = tmp[y * SW + sx]; } } }
  /* 2. déchirures de ligne, parfois teintées */
  int nb = (int)(Gt * 8); for (int k = 0; k < nb; k++) { int y0 = rndi(SH), hh = 1 + rndi(2 + (int)(7 * Gt)), dx = (int)((frnd() - 0.5f) * 260 * Gt); if (!dx) continue; uint32_t tc = pal(); int tint = frnd() < 0.5f ? 110 + rndi(110) : 0;
    for (int y = y0; y < y0 + hh && y < SH; y++) for (int x = 0; x < SW; x++) { int sx = x - dx; sx = sx < 0 ? sx + SW : sx >= SW ? sx - SW : sx; px[y * SW + x] = tint ? mixpx(tmp[y * SW + sx], tc, tint) : tmp[y * SW + sx]; } }
  /* 3. bavure chromatique rouge / vert, saute de ligne en ligne */
  if (Gr > 0.2f && glq < 1) { static uint32_t rowb[SW]; int d0 = 1 + (int)(Gr * 3);
    for (int y = 0; y < SH; y++) { int d = d0 + (Gr > 0.5f && frnd() < 0.12f ? rndi(2 + (int)(Gr * 9)) : 0); memcpy(rowb, px + y * SW, SW * 4);
      for (int x = 0; x < SW; x++) { int xr = x + d < SW ? x + d : SW - 1, xb = x - d > 0 ? x - d : 0; px[y * SW + x] = 0xFF000000 | (rowb[xr] & 0xFF0000) | (rowb[xb] & 0x00FF00) | (rowb[x] & 0x0000FF); } } }
  /* 4. lignes de flash fines pleine largeur (rouge / vert / blanc) + barre de maintien */
  if (Gi > 0.2f && stickAct > 0.1f) { int n = (int)(Gi * 5); for (int k = 0; k < n; k++) { int y0 = rndi(SH), hh = 1 + rndi(2 + (int)(Gi * 3)); uint32_t c = pal(); int a = 100 + rndi(100);
      for (int y = y0; y < y0 + hh && y < SH; y++) for (int x = 0; x < SW; x++) px[y * SW + x] = mixpx(px[y * SW + x], c, a); }
    if (Gi > 0.6f && frnd() < 0.5f) { int y0 = rndi(SH - 50); for (int y = 0; y < 44; y++) { int a = (int)(80 * sinf(y / 44.0f * 3.14159f)); for (int x = 0; x < SW; x++) px[(y0 + y) * SW + x] = mixpx(px[(y0 + y) * SW + x], 0xFFFFFFFF, a); } } }
  /* 5. neige de télé: traînées horizontales + bandes de statique */
  if ((G > 0.3f || ge[GT_NOISE] > 0.1f) && glq < 2 && stickAct > 0.1f) { int ns = (int)(G * 4 + ge[GT_NOISE] * 6);
    for (int k = 0; k < ns; k++) { int y = rndi(SH), x0 = rndi(SW), len = 10 + rndi(30 + (int)(250 * G)); if (x0 + len > SW) len = SW - x0; uint32_t c = frnd() < 0.6f ? 0xFFFFFFFF : pal();
      for (int x = x0; x < x0 + len; x++) px[y * SW + x] = mixpx(px[y * SW + x], c, 90 + rndi(165)); }
    if (G > 1.3f) { int nbd = (int)((G - 1.2f) * 2); for (int k = 0; k < nbd; k++) { int y0 = rndi(SH - 8), hh = 2 + rndi(6); for (int y = y0; y < y0 + hh; y++) for (int x = 0; x < SW; x++) { int v = rndi(256); px[y * SW + x] = mixpx(px[y * SW + x], rgba(v, v, v, 255), 200); } } } }
  /* 6. flash plein écran entrelacé */
  if (G > 1.0f && glq < 2 && stickAct > 0.1f && frnd() < (G - 0.9f) * 0.25f) { uint32_t c = pal(); int a = 40 + rndi(70); for (int y = 0; y < SH; y++) { int aa = (y & 1) ? a / 2 : a; for (int x = 0; x < SW; x++) px[y * SW + x] = mixpx(px[y * SW + x], c, aa); } }
  /* 7. lignes de balayage CRT */
  if (G > 0.5f && glq < 1) { float k = fminf(1, (G - 0.4f) / 1.0f); int sh = (int)(255 * (1 - 0.3f * k)); for (int y = 0; y < SH; y += 2) for (int x = 0; x < SW; x++) { uint32_t c = px[y * SW + x]; px[y * SW + x] = 0xFF000000 | ((((c >> 16) & 255) * sh >> 8) << 16) | ((((c >> 8) & 255) * sh >> 8) << 8) | (((c & 255) * sh) >> 8); } }
  /* 8. perte de synchro verticale */
  if (G > 1.2f && frnd() < 0.25f) { int dy = (int)((frnd() - 0.5f) * (G - 1.1f) * 90); if (dy) { memcpy(tmp, px, SW * SH * 4); for (int y = 0; y < SH; y++) { int sy = (y - dy + SH * 4) % SH; memcpy(px + y * SW, tmp + sy * SW, SW * 4); } } }
  /* 9. rétroaction: l'image précédente revient, décalée par le waveform; les traits s'étirent en formes génératives */
  if (G > 0.7f && glq < 1) { int oy = (frnd() < 0.5f ? -1 : 1) * (1 + (int)(G * 2)); int k = (int)(90 * fminf(1, G - 0.5f)); fbOn = 1;
    for (int y = 0; y < SH; y++) { int dx = (int)(scv(y * 2.0f + ph * 7) * G * 8), sy = y + oy; sy = sy < 0 ? sy + SH : sy >= SH ? sy - SH : sy; uint32_t *f = fb + sy * SW, *o = px + y * SW;
      for (int x = 0; x < SW; x++) { int sx = x + dx; sx = sx < 0 ? 0 : sx >= SW ? SW - 1 : sx; uint32_t c = o[x], h = f[sx];
        int r = ((c >> 16) & 255) + ((((h >> 16) & 255) * k) >> 8), gg = ((c >> 8) & 255) + ((((h >> 8) & 255) * k) >> 8), bb = (c & 255) + (((h & 255) * k) >> 8); o[x] = 0xFF000000 | ((r > 255 ? 255 : r) << 16) | ((gg > 255 ? 255 : gg) << 8) | (bb > 255 ? 255 : bb); } }
    for (int i = 0; i < SW * SH; i++) { uint32_t c = px[i]; fb[i] = 0xFF000000 | ((((c >> 16) & 255) * 236 >> 8) << 16) | ((((c >> 8) & 255) * 236 >> 8) << 8) | ((c & 255) * 236 >> 8); } }
  else if (fbOn) { memset(fb, 0, SW * SH * 4); fbOn = 0; }
}
/* ---------- enregistreur de gestes du stick ----------
 * Clic du stick (L3) MAINTENU = enregistre; relâché = le geste tourne en boucle (durée libre, indépendante du tempo).
 * Nouvel appui = nouvel enregistrement; appui bref (< 0,3 s) = efface. En lecture, bouger le stick reprend la main. */
enum { REC_IDLE, REC_REC, REC_PLAY }; static int holdClear;   /* short stick click: also drops the held stick value */
#define RECMAX 14000
typedef struct { int state, n; float t[RECMAX], x[RECMAX], y[RECMAX]; double t0, dur, pt; } Rec;
static Rec recs[NTRK];   /* one gesture recorder per track */
#define rec recs[cur]
static void rec_begin(double now) { rec.n = 0; rec.t0 = now; rec.state = REC_REC; gl_add(GT_INV, 0.3f); }
static void rec_end(double now) {
  rec.dur = now - rec.t0; if (rec.n < 4 || rec.dur < 0.3) { rec.state = REC_IDLE; holdClear = 1; } else { rec.state = REC_PLAY; rec.pt = 0; } gl_add(GT_TEAR, 0.3f);
}
static void rec_at(double t, float *x, float *y) {
  int i = 0; while (i + 1 < rec.n && rec.t[i + 1] <= t) i++; int j = i + 1 < rec.n ? i + 1 : i; float t0 = rec.t[i], t1 = rec.t[j], k = t1 > t0 ? (float)((t - t0) / (t1 - t0)) : 0; if (k > 1) k = 1; if (k < 0) k = 0;
  *x = rec.x[i] + (rec.x[j] - rec.x[i]) * k; *y = rec.y[i] + (rec.y[j] - rec.y[i]) * k;
}
static void rec_play_only(int t, double dt, float *sx, float *sy) {   /* the loop of a track that is not the selected one keeps playing */
  int sv = cur; cur = t; if (rec.state == REC_PLAY) { rec.pt += dt; if (rec.pt >= rec.dur) rec.pt = fmod(rec.pt, rec.dur); if (hypotf(*sx, *sy) < 0.12f) rec_at(rec.pt, sx, sy); } cur = sv;
}
static void rec_step(double now, double dt, float *sx, float *sy) {
  if (rec.state == REC_REC) { double t = now - rec.t0; if (rec.n < RECMAX && t < 60) { rec.t[rec.n] = (float)t; rec.x[rec.n] = *sx; rec.y[rec.n] = *sy; rec.n++; } else rec_end(now); }
  else if (rec.state == REC_PLAY) { rec.pt += dt; if (rec.pt >= rec.dur) rec.pt = fmod(rec.pt, rec.dur); if (hypotf(*sx, *sy) < 0.12f) rec_at(rec.pt, sx, sy); }
}
/* le dessin du geste, mis en avant, en 3D qui tourne lentement (l'axe de profondeur est le temps) */
static double gt;
static void proj(float x, float y, float z, float cx, float cy, float R, float *ox, float *oy, float *dp) {
  float a = 0.75f + (float)gt * 0.17f, p = 0.5f + 0.12f * sinf((float)gt * 0.18f), ca = cosf(a), sa = sinf(a), cp = cosf(p), sp = sinf(p);
  float x1 = x * ca + z * sa, z1 = -x * sa + z * ca, y2 = y * cp - z1 * sp, z2 = y * sp + z1 * cp, f = 1.0f / (1.0f - z2 * 0.35f);
  *ox = cx + x1 * f * R; *oy = cy + y2 * f * R; *dp = z2;
}
static uint32_t shade(uint32_t col, float dp, float k) { float s = fminf(1, fmaxf(0, (dp + 1) * 0.5f)); int a = (int)(((col >> 24) & 255) * (0.35f + 0.65f * s) * k); return (col & 0xFFFFFF) | ((uint32_t)(a > 255 ? 255 : a) << 24); }
static uint32_t trailTint; static float trailAlpha = 1;   /* ghost passes of the 3D rotation: green / white */
static void gesture_path(Gfx *g, float cx, float cy, float R, float w, uint32_t col) {
  if (trailTint) col = (trailTint & 0xFFFFFF) | ((uint32_t)(((col >> 24) & 255) * trailAlpha) << 24);
  float lx = 0, ly = 0; int np = rec.state == REC_PLAY ? 160 : (rec.n > 320 ? 320 : rec.n);
  for (int i = 0; i < np; i++) { float x, y; if (rec.state == REC_PLAY) rec_at(rec.dur * i / np, &x, &y); else { int k = rec.n > 320 ? i * rec.n / 320 : i; x = rec.x[k]; y = rec.y[k]; }
    float u = np > 1 ? (float)i / (np - 1) : 0, sx, sy, dp; proj(x, y, (u - 0.5f) * 1.6f, cx, cy, R, &sx, &sy, &dp); if (i) g_line(g, lx, ly, sx, sy, w * (0.7f + 0.3f * (dp + 1)), shade(col, dp, 1)); lx = sx; ly = sy; }
}
/* trace vivante: les ~2 dernières secondes du stick (ou du geste en lecture), en ruban 3D */
static float trx[256], try_[256]; static double trt[256]; static int trw;
static void trail_push(double t) { trx[trw & 255] = E.sx; try_[trw & 255] = E.sy; trt[trw & 255] = t; trw++; }
static void trail_draw(Gfx *g, float cx, float cy, float R, float hue, double t) {
  const double win = 2.2; float mx = 0; for (int i = 1; i <= 255 && i <= trw; i++) { int k = (trw - i) & 255; if (t - trt[k] > win) break; mx = fmaxf(mx, hypotf(trx[k], try_[k])); }
  if (mx < 0.15f) return; float lx = 0, ly = 0; int first = 1;
  for (int i = 255; i >= 1; i--) { if (i > trw) continue; int k = (trw - i) & 255; double age = t - trt[k]; if (age > win) continue; float u = 1 - (float)(age / win), sx, sy, dp;
    proj(trx[k], try_[k], (u - 0.5f) * 1.6f, cx, cy, R, &sx, &sy, &dp); if (!first) g_line(g, lx, ly, sx, sy, 1 + 2.5f * u * (0.7f + 0.3f * (dp + 1)), shade(trailTint ? ((trailTint & 0xFFFFFF) | ((uint32_t)(255 * 0.8f * u * trailAlpha) << 24)) : hsl(hue, 0.9f, 0.62f, 0.85f * u), dp, 1)); first = 0; lx = sx; ly = sy; }
  float sx, sy, dp; proj(trx[(trw - 1) & 255], try_[(trw - 1) & 255], 0.8f, cx, cy, R, &sx, &sy, &dp); if (!trailTint) g_glow(g, sx, sy, 18, hsl(hue, 1, 0.6f, 1));
}
/* flashy green and white trails of the 3D rotation of the stick trace and of the recorded gesture: earlier orientations, fading */
static void trails3d(Gfx *g, float cx, float cy, float R, float hue, double t) {
  double sv = gt; float fl = frnd() < 0.5f ? 1.0f : 0.55f; int ng = glq >= 2 ? 2 : glq >= 1 ? 3 : 5;
  for (int gh = ng; gh >= 1; gh--) { gt = sv - gh * 0.25; trailTint = (gh & 1) ? 0xFF28FF5Au : 0xFFFFFFFFu; trailAlpha = 0.95f * (1 - gh / (float)(ng + 1)) * fl;
    trail_draw(g, cx, cy, R, hue, t); if (rec.state != REC_IDLE) gesture_path(g, cx, cy, R, 2.5f, rgba(255, 255, 255, 235)); }
  gt = sv; trailTint = 0; trailAlpha = 1;
}
static void gesture_front(Gfx *g, float cx, float cy, float R, double t) {
  uint32_t cr = rgba(255, 45, 0, 255), cw = rgba(255, 255, 255, 255); char b[32]; if (rec.state == REC_IDLE) return;
  gesture_path(g, cx, cy, R, 5, A(cw, 60)); gesture_path(g, cx, cy, R, 2.5f, A(cw, 235));   /* same white as the cylinder */
  if (rec.state == REC_REC) { int i = rec.n ? rec.n - 1 : 0; float x, y, dp; proj(rec.x[i], rec.y[i], 0.8f, cx, cy, R, &x, &y, &dp); g_glow(g, x, y, 30, cr); g_disc(g, x, y, 6, cw);
    if (((int)(t * 3)) & 1) g_disc(g, cx - 44, cy - R - 24, 6, cr); snprintf(b, sizeof b, "REC %.1fs", (float)(t - rec.t0)); g_text(g, cx + 6, cy - R - 31, b, 2, cr, 1); }
  else { for (int k = 14; k >= 0; k--) { double tt = rec.pt - k * 0.03; if (tt < 0) tt += rec.dur; float x, y, sx, sy, dp; rec_at(tt, &x, &y); proj(x, y, ((float)(tt / rec.dur) - 0.5f) * 1.6f, cx, cy, R, &sx, &sy, &dp); float f = 1 - k / 15.0f; g_disc(g, sx, sy, 2 + 5 * f, A(cw, (int)(60 + 190 * f))); }
    float x, y, sx, sy, dp; rec_at(rec.pt, &x, &y); proj(x, y, ((float)(rec.pt / rec.dur) - 0.5f) * 1.6f, cx, cy, R, &sx, &sy, &dp); g_glow(g, sx, sy, 36, cw);
    snprintf(b, sizeof b, "LOOP %.1fs", rec.dur); g_text(g, cx, cy - R - 31, b, 2, cr, 1); g_rect(g, (int)cx - 60, (int)cy - R - 10, (int)(120 * rec.pt / rec.dur), 3, cr); }
}
/* ---------- édition de motif ---------- */
static int ecur, layer; static int pendPreset[NTRK] = { -1, -1, -1, -1, -1 }; static const char *RATEN[5] = { "/4", "/2", "x1", "x2", "x4" };   /* layer: 0 base, 1 Select = édition, 2 Start = actions, 3 les deux */
static float clearProg, quitProg, volShow, gridShow, fxFiltShow; static int randOn, rrow; static uint8_t undo_[NTRK][NCELL];
static const uint8_t ORDV[17] = { 16, 15, 14, 13, 12, 11, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 17 };   /* valeurs SUB triées par hauteur: -7 … +9, +12 */
static const int SEMI[18] = { 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, -1, -2, -3, -4, -5, -7, 12 };
static int helpOn;
static void fmt_slice(char *b, int n, char *sub, int ns) {
  float sb = E.slice_beats, beatsec = 60.0f / E.bpm, denom = 4.0f / sb; sub[0] = 0;
  if (denom > 600) { snprintf(b, n, "BUZZ"); snprintf(sub, ns, "%d HZ", (int)(1.0f / (sb * beatsec))); } else snprintf(b, n, "1/%d", (int)(denom + 0.5f));
}
/* le waveform se mélange au glitch: marches, pics, segments rouge/vert/blanc, figure XY générative */
/* background: five identical rings forming a cylinder that turns slowly. Every ring answers differently:
 *  0 LOW   (sub / kick): the ring breathes and undulates with the bass
 *  1 MID   : the ring is squeezed into a rotating ellipse by the mid band
 *  2 HIGH  : needles, the height of each one is the high band (hats, clicks)
 *  3 FULL  : the waveform pushes the ring sideways, along the cylinder axis (a wavy 3D ring)
 *  4 HITS  : shock waves leave the ring at every drum / glitch hit; a bright hand follows the DRUM step
 * The red, green and blue copies are delayed in time (RGB delay): each change leaves a coloured fringe that settles. */
static float vcy, vsy, vct, vst;
static float cylz;   /* depth of the last projected point (for depth cueing) */
static void cyl_p(float X, float Y, float Z, float *sx, float *sy) {
  float x1 = X * vcy + Z * vsy, z1 = -X * vsy + Z * vcy, y2 = Y * vct - z1 * vst, z2 = Y * vst + z1 * vct, f = 1.0f / (1.0f - z2 * 0.25f);
  *sx = 432 + x1 * f * 112; *sy = 360 + y2 * f * 112; cylz = z2;   /* centre of the animation: lower and more central */
}
static void ring3d(Gfx *g, float X, float r, float wob, float wph, uint32_t rgb, float w, float a0, float a1, int n, int al) {   /* an arc of a ring in the cylinder frame, depth-cued */
  float px = 0, py = 0; for (int i = 0; i <= n; i++) { float th = a0 + (a1 - a0) * i / n, rr = r + wob * sinf(8 * th + wph), sx, sy; cyl_p(X, rr * cosf(th), rr * sinf(th), &sx, &sy);
    if (i) { float dc = fminf(1, fmaxf(0, (cylz + 0.5f) / 1.0f)); g_line(g, px, py, sx, sy, w * (0.7f + 0.3f * dc), (rgb & 0xFFFFFF) | ((uint32_t)(al * (0.45f + 0.55f * dc)) << 24)); } px = sx; py = sy; }
}
static float rX_[5], rE_[5]; static float shx[5][48], shy[5][48]; static double shT[5]; static int shw[5];   /* per-track ring: offset along the axis (stick Y) and squeeze into an ellipse (stick X) */
static void ringpt(int k, float th, float r, float dz, float *sx, float *sy) { cyl_p(rX_[k] + dz, r * cosf(th) * (1 + rE_[k]), r * sinf(th) * (1 - rE_[k]), sx, sy); }
static void bg_wave(Gfx *g, float hue) {
  enum { NS = 120, HD = 12, NR = 5 }; static float hr[NR][HD][NS], hz[HD][NS], tr_[NR][NS], tz_[NS], kickE, rmsL, rmsM; static int hw; static double lastT; static uint32_t lastk, lastd, lastg;
  static struct { double t0; int ch; } rip[6];
  float D = E.destr;
  if (E.hitflash[TK_DRUM] != lastd || E.hitflash[TK_GLITCH] != lastg) { lastd = E.hitflash[TK_DRUM]; lastg = E.hitflash[TK_GLITCH]; static int rn; rip[rn % 6].t0 = gt; rip[rn % 6].ch = rn % 3; rn++; }
  if (gt - lastT > 0.02) { lastT = gt;   /* ~50 Hz */
    static float rmsT[NR]; float T[NR][NS], TZ[NS];   /* every ring listens to ITS track only */
    for (int k = 0; k < NR; k++) { float l1 = 0, l2 = 0, a1 = 1 - expf(-TAU * 150.0f / 11025.0f), a2 = 1 - expf(-TAU * 900.0f / 11025.0f), sq = 0; static float low[512], mid[512], hi[512], fu[512];
      for (int i = 0; i < 512; i++) { float x = E.tscope[k][(E.scope_w + i) & 511]; l1 += (x - l1) * a1; l2 += (x - l2) * a2; low[i] = l1; mid[i] = l2 - l1; hi[i] = x - l2; fu[i] = x; sq += x * x; }
      rmsT[k] = sqrtf(sq / 512); float phi = (float)gt * 1.1f;
      for (int i = 0; i < NS; i++) { int id = i * 512 / NS; float th = TAU * i / NS;
        switch (k) { case 0: T[k][i] = low[id] * 2.4f; break; case 1: T[k][i] = mid[id] * 2.0f + rmsT[k] * 2.0f * cosf(2 * (th - phi)); break; case 2: T[k][i] = (fabsf(hi[id]) + fabsf(mid[id]) * 0.6f) * 6.0f; break;
          case 3: T[k][i] = fu[id] * 0.45f; TZ[i] = fu[id] * 1.6f; break; default: T[k][i] = low[id] * 2.6f; } } 
      if (k == 3) for (int i = 0; i < NS; i++) { float s = (TZ[(i + NS - 1) % NS] + 2 * TZ[i] + TZ[(i + 1) % NS]) * 0.25f; tz_[i] += (s - tz_[i]) * 0.3f; hz[hw % HD][i] = tz_[i]; } }
    for (int k = 0; k < 5; k++) for (int i = 0; i < NS; i++) { float s = (T[k][(i + NS - 1) % NS] + 2 * T[k][i] + T[k][(i + 1) % NS]) * 0.25f; if (k == 2) s = T[k][i]; if (s > 1.4f) s = 1.4f; if (s < -1.4f) s = -1.4f; float lr = k == 2 ? 0.55f : 0.3f; tr_[k][i] += (s - tr_[k][i]) * lr; hr[k][hw % HD][i] = tr_[k][i]; }
    hw++; }
  /* incidents: every track throws its own event into the 3D scene at each of its hits */
  typedef struct { double t0; int trk; float a, b; } Inc; static Inc inc[32]; static int incN; static uint32_t lastH[NTRK]; static double lastSp[NTRK]; static float kickJ, subE, env[NTRK], ssx[NTRK], ssy[NTRK], spk[NR]; static double lastG;
  for (int t = 0; t < NTRK; t++) if (E.hitflash[t] != lastH[t]) { lastH[t] = E.hitflash[t]; env[t] = (E.mute[t] || t == TK_GLITCH) ? 0 : 1; if (gt - lastSp[t] > 0.05) { lastSp[t] = gt; Inc *n = &inc[incN++ & 31]; n->t0 = gt; n->trk = t; n->a = frnd(); n->b = frnd(); if (t == TK_KICK) kickJ = 1; if (t == TK_SUB) subE = 1; } }
  kickJ *= 0.9f; subE *= 0.96f;
  static const uint32_t CH[3] = { 0xFFFF3050u, 0xFF30FF70u, 0xFF4090FFu };   /* red, green, blue */
  static const int DELAY[3] = { 0, 4, 8 };
  int seg = glq >= 1 ? 60 : NS, stp = NS / seg; float amp = (0.2f + 0.1f * D) * 0.75f, R = 0.375f, SP = 0.46f;   /* a SUB hit stretches the cylinder */   /* rings 25 % smaller */
  float yaw = 0.75f + (float)gt * 0.17f, tilt = 0.5f + 0.12f * sinf((float)gt * 0.18f), spin = (float)gt * 0.0425f;
  vcy = cosf(yaw); vsy = sinf(yaw); vct = cosf(tilt); vst = sinf(tilt);
  float rRd[NR]; { float dtg = (float)(gt - lastG); if (dtg < 0 || dtg > 0.2f) dtg = 0.016f; lastG = gt;   /* every ring IS a track: hits, stick, tape, reverse */
    for (int k = 0; k < NR; k++) { env[k] *= 0.9f; ssx[k] += (E.tsx[k] - ssx[k]) * 0.3f; ssy[k] += (E.tsy[k] - ssy[k]) * 0.3f;
      rX_[k] = (k - 2) * SP - ssy[k] * 0.14f; rE_[k] = ssx[k] * 0.3f; rRd[k] = R * (1 + 0.14f * env[k]);
      spk[k] += dtg * 0.0425f * (k + 1) * (1 + 2.5f * env[k]) * (E.treverse[k] ? -1.0f : 1.0f) * (E.ttape[k] ? 0.25f : 1.0f); } }
  float dep[NR]; int ord[NR];
  for (int k = 0; k < NR; k++) { dep[k] = -((k - 2) * SP) * vsy; ord[k] = k; }
  for (int a = 0; a < NR; a++) for (int b = a + 1; b < NR; b++) if (dep[ord[b]] < dep[ord[a]]) { int t = ord[a]; ord[a] = ord[b]; ord[b] = t; }   /* far to near */
  static float ringx[NR][NS + 1], ringy[NR][NS + 1];
  { int ng = glq >= 2 ? 0 : glq >= 1 ? 3 : 6; float fl = frnd() < 0.5f ? 1.0f : 0.6f; int fc = (((hw - 1) % HD) + HD) % HD;   /* flashy green / white trails: earlier orientations of the whole cylinder */
    for (int gh = ng; gh >= 1; gh--) { float yg = yaw - gh * 0.075f, tg = tilt - gh * 0.012f; vcy = cosf(yg); vsy = sinf(yg); vct = cosf(tg); vst = sinf(tg);
      uint32_t tc = (gh & 1) ? 0x28FF5Au : 0xFFFFFFu; int al = (int)(255 * 0.85f * (1 - gh / (float)(ng + 1)) * fl * (0.45f + 1.2f * E.level)); if (al > 255) al = 255;
      for (int k = 0; k < NR; k++) { float px = 0, py = 0;
        for (int i = 0; i <= NS; i += 2 * stp) { int id = i % NS; float d = k == 2 ? 0 : hr[k][fc][id], r = rRd[k] + d * amp * (k == 3 ? 0.4f : 1.0f), th = TAU * id / NS + spk[k], sx, sy; ringpt(k, th, r, k == 3 ? hz[fc][id] * 0.26f : 0, &sx, &sy);
          if (i) g_line(g, px, py, sx, sy, 1.6f, tc | ((uint32_t)al << 24)); px = sx; py = sy; } } }
    vcy = cosf(yaw); vsy = sinf(yaw); vct = cosf(tilt); vst = sinf(tilt); }
  for (int oi = 0; oi < NR; oi++) { int k = ord[oi]; float Rk = rRd[k]; int sel = k == cur; float vk = E.mute[k] ? 0.22f : 0.55f + 0.45f * fminf(1, E.vol[k]);
    for (int i = 0; i <= NS; i += stp) { float th = TAU * (i % NS) / NS + spk[k], sx, sy; ringpt(k, th, Rk, 0, &sx, &sy); ringx[k][i] = sx; ringy[k][i] = sy; }
    for (int ch = 2; ch >= 0; ch--) { if (E.tfreeze[k] && ch) continue; int fr = (((hw - 1 - DELAY[ch]) % HD) + HD) % HD; if (hw < HD) fr = hw > 0 ? hw - 1 : 0; float px = 0, py = 0; uint32_t cc = E.tfreeze[k] ? 0xFFFFFFu : (CH[ch] & 0xFFFFFF); int al = (int)((ch == 0 ? 215 : 150) * vk);
      for (int i = 0; i <= NS; i += stp) { int id = i % NS; float th = TAU * id / NS + spk[k], d = k == 2 ? 0 : hr[k][fr][id], sx, sy;
        float r = Rk + d * amp * (k == 3 ? 0.4f : 1.0f) + env[k] * 0.045f * sinf((3 + k) * th + (float)gt * 14) + (k == 2 ? hypotf(ssx[2], ssy[2]) * 0.05f * sinf(6 * th + (float)gt * 8) : 0), dz = k == 3 ? hz[fr][id] * 0.26f : 0; ringpt(k, th, r, dz, &sx, &sy);
        if (i) { float dc = fminf(1, fmaxf(0, (cylz + 0.5f) / 1.0f)); g_line(g, px, py, sx, sy, (ch == 0 ? 2.4f : 1.8f) * (0.65f + 0.5f * dc), cc | ((uint32_t)(al * (0.4f + 0.6f * dc)) << 24)); } px = sx; py = sy; } }
    if (sel) for (int i = stp; i <= NS; i += stp) g_line(g, ringx[k][i - stp], ringy[k][i - stp], ringx[k][i], ringy[k][i], 1.6f, rgba(255, 45, 0, 200));   /* the selected track */
    if (E.tds[k] > 0.01f) ring3d(g, rX_[k], Rk * 1.08f, 0, 0, 0xFF2D00, 2.6f, -1.5708f, -1.5708f + TAU * E.tds[k], (int)(48 * E.tds[k]) + 2, 255);   /* its destruction */
    if (E.troll[k]) for (int s = 0; s < 6; s++) ring3d(g, rX_[k], Rk * 1.04f, 0, 0, 0xFFFFFF, 3, spk[k] + TAU * s / 6, spk[k] + TAU * s / 6 + 0.25f, 5, 230);   /* roll: bright arcs */
    { int ln = E.len[k] * SUBDIV; if (ln > 0) {   /* the pattern drawn on the ring, and the playhead */
        for (int c = 0; c < ln && c < NCELL; c++) if (E.pat[k][c]) { float th = TAU * c / ln + spk[k], x0, y0, x1, y1; ringpt(k, th, Rk, 0, &x0, &y0); ringpt(k, th, Rk * 1.09f, 0, &x1, &y1); g_line(g, x0, y0, x1, y1, 1.4f, rgba(255, 255, 255, (int)(150 * vk))); }
        float ph = (float)E.tstep[k] / ln; for (int q = 10; q >= 0; q--) { float th = TAU * (ph - q * 0.006f) + spk[k], sx, sy; ringpt(k, th, Rk, 0, &sx, &sy); g_disc(g, sx, sy, 5.5f - q * 0.4f, sel ? rgba(255, 45, 0, (int)((1 - q / 11.0f) * 240)) : rgba(255, 255, 255, (int)((1 - q / 11.0f) * 200 * vk))); } } }
    { float vx = ssx[k], vy = ssy[k]; int w = shw[k] & 47;   /* the stick of THIS track draws its movement on this ring, as a 3D ribbon */
      if (gt - shT[k] > 0.025) { shT[k] = gt; shx[k][w] = vx; shy[k][w] = vy; shw[k]++; }
      float mx = 0; for (int q = 0; q < 48; q++) mx = fmaxf(mx, hypotf(shx[k][q], shy[k][q]));
      if (mx > 0.15f) { float lx = 0, ly = 0; for (int q = 1; q <= 48; q++) { int id = (shw[k] - q) & 47; float u = 1 - q / 48.0f, sx, sy; cyl_p(rX_[k] + (u - 0.5f) * 0.16f, shy[k][id] * Rk * 0.9f, shx[k][id] * Rk * 0.9f, &sx, &sy);
          if (q > 1) g_line(g, lx, ly, sx, sy, 0.8f + 2.2f * u, sel ? rgba(255, 45, 0, (int)(230 * u)) : rgba(255, 255, 255, (int)(210 * u * vk))); lx = sx; ly = sy; } }
      if (hypotf(vx, vy) > 0.12f) { float ax, ay, bx, by; cyl_p(rX_[k], 0, 0, &ax, &ay); cyl_p(rX_[k] + 0.08f, vy * Rk * 0.9f, vx * Rk * 0.9f, &bx, &by); g_line(g, ax, ay, bx, by, 1.2f, rgba(255, 255, 255, 140)); g_glow(g, bx, by, 14, rgba(255, 255, 255, 200)); g_disc(g, bx, by, 3, rgba(255, 255, 255, 255)); } }   /* the stick of THIS track */
    if (oi > 0) { int kp = ord[oi - 1]; for (int i = 0; i < NS; i += 12 * stp) g_line(g, ringx[k][i], ringy[k][i], ringx[kp][i], ringy[kp][i], 1, rgba(255, 255, 255, 30)); }   /* ribs of the cylinder */
  }
  /* the incidents, one family per track: KICK shock waves, CLICK sparks, GLITCH torn arcs, SLICE a cutting plane, SUB a deep wave */
  for (int q = 0; q < 32; q++) { Inc *n = &inc[q]; double age = gt - n->t0; if (n->t0 <= 0 || age < 0 || age > 1.0) continue; float u;
    switch (n->trk) {
      case TK_KICK: u = (float)(age / 0.55); if (u >= 1) break;
        for (int s = 0; s < 2; s++) ring3d(g, rX_[0] + (s ? 0.12f : -0.12f) * u, R * (1 + 1.0f * u * (1 + 0.3f * s)), 0, 0, 0xFFFFFF, 2.8f * (1 - u) + 0.8f, 0, TAU, 48, (int)(230 * (1 - u))); break;
      case TK_CLICK: u = (float)(age / 0.4); if (u >= 1) break;
        for (int p = 0; p < 8; p++) { float th = TAU * (n->a + p / 8.0f), X1 = rX_[1] + (p & 1 ? 1 : -1) * 0.12f * u * (0.5f + n->b), r1 = R + 0.4f * u, r0 = R + 0.4f * fmaxf(0, u - 0.14f), x0, y0, x1, y1;
          cyl_p(rX_[1] + (p & 1 ? 1 : -1) * 0.12f * fmaxf(0, u - 0.14f) * (0.5f + n->b), r0 * cosf(th), r0 * sinf(th), &x0, &y0); cyl_p(X1, r1 * cosf(th), r1 * sinf(th), &x1, &y1); g_line(g, x0, y0, x1, y1, 1.8f, ((p & 1) ? 0x28FF5Au : 0xFFFFFFu) | ((uint32_t)(255 * (1 - u)) << 24)); } break;
      case TK_GLITCH: break;   /* the GLITCH ring reacts to its stick only */
        u = (float)(age / 0.3); if (u >= 1) break;
        for (int ch = 0; ch < 3; ch++) { static const uint32_t cc3[3] = { 0xFF3050u, 0x30FF70u, 0x4090FFu }; ring3d(g, rX_[2] + (n->b - 0.5f) * 0.1f + (ch - 1) * 0.03f, R * 1.12f, 0, 0, cc3[ch], 2.4f, TAU * n->a, TAU * n->a + 0.9f, 14, (int)(235 * (1 - u))); } break;
      case TK_DRUM: u = (float)(age / 0.5); if (u >= 1) break;
        { float X = rX_[3] + (u - 0.5f) * 0.14f; ring3d(g, X, R * 1.22f, 0, 0, 0xFFFFFF, 2.6f, 0, TAU, 48, (int)(240 * (1 - u * 0.5f)));
          for (int sp = 0; sp < 8; sp++) { float th = TAU * sp / 8, x0, y0, x1, y1; cyl_p(X, 0, 0, &x0, &y0); cyl_p(X, R * 1.22f * cosf(th), R * 1.22f * sinf(th), &x1, &y1); g_line(g, x0, y0, x1, y1, 1, rgba(255, 255, 255, (int)(90 * (1 - u)))); } } break;
      default: u = (float)(age / 0.9); if (u >= 1) break;
        ring3d(g, rX_[4], R * (1.2f + 0.6f * u), 0.04f * (1 - u), (float)age * 12, 0xFFFFFF, 3.2f, 0, TAU, 64, (int)(170 * (1 - u))); ring3d(g, rX_[4] + 0.08f * u, R * (1.1f + 0.4f * u), 0, 0, 0xFFFFFF, 1.6f, 0, TAU, 48, (int)(120 * (1 - u))); break;
    } }
}
/* response of the track low-pass (ladder, 24 dB/oct, resonant): drawn on a log-frequency axis, -36..+18 dB */
static void filt_curve(Gfx *g, int x, int y, int w, int h, float cut, float res, uint32_t col, int big) {
  g_rect(g, x, y, w, h, rgba(8, 8, 8, 255)); g_frame(g, x, y, w, h, 1, A(col, 70)); float kk = 4.0f * res, mk = 1.0f + 0.5f * kk; int py = -1;   /* ladder 24 dB/oct: 4 poles at the cutoff, feedback k */
  float fcc = cut; for (int i = 0; i < w; i++) { float f = 60.0f * powf(16000.0f / 60.0f, i / (float)(w - 1)), r = f / fcc, a_ = 1 - r * r, b_ = 2 * r, re_ = a_ * a_ - b_ * b_ + kk, im_ = 2 * a_ * b_, hh = mk / sqrtf(re_ * re_ + im_ * im_), db = 20 * log10f(hh);
    float u = (db + 36) / 54.0f; if (u < 0) u = 0; if (u > 1) u = 1; int yy = y + h - 1 - (int)(u * (h - 2)); g_rect(g, x + i, yy, 1, y + h - yy - 1 > 0 ? y + h - yy - 1 : 1, A(col, big ? 90 : 70));
    if (py >= 0) g_line(g, x + i - 1, (float)py, x + i, (float)yy, 1, col); py = yy; }
  { float xc = x + (w - 1) * logf(cut / 60.0f) / logf(16000.0f / 60.0f); g_rect(g, (int)xc, y, 1, h, A(rgba(255, 255, 255, 255), 120));
    if (big) { float rp = 1.0f, a2 = 1 - rp * rp, b2 = 2 * rp, rr2 = a2 * a2 - b2 * b2 + kk, ii2 = 2 * a2 * b2, hh = mk / sqrtf(rr2 * rr2 + ii2 * ii2), db = 20 * log10f(hh), u = (db + 36) / 54.0f; if (u > 1) u = 1; if (u < 0) u = 0; float yy = y + h - 1 - u * (h - 2); g_glow(g, xc, yy, 16, col); g_disc(g, xc, yy, 4, rgba(255, 255, 255, 255)); } }
}
static void vol_bar(Gfx *g, int x, int y, int w, int h, float vol, uint32_t col, int horiz) {
  g_rect(g, x, y, w, h, rgba(8, 8, 8, 255)); g_frame(g, x, y, w, h, 1, A(col, 70));
  if (horiz) { int fw = (int)((w - 2) * vol / 1.5f); if (fw > w - 2) fw = w - 2; g_rect(g, x + 1, y + 1, fw, h - 2, col); int tx = x + 1 + (int)((w - 2) / 1.5f); g_rect(g, tx, y - 2, 1, h + 4, A(rgba(255, 255, 255, 255), 170)); return; }
  int fh = (int)((h - 2) * vol / 1.5f); if (fh > h - 2) fh = h - 2; g_rect(g, x + 1, y + h - 1 - fh, w - 2, fh, col);
  int ty = y + h - 1 - (int)((h - 2) / 1.5f); g_rect(g, x - 2, ty, w + 4, 1, A(rgba(255, 255, 255, 255), 150));   /* tick: 100 % */
}
/* ---------- settings (saved in settings.cfg next to the binary) ---------- */
/* MIDI CLOCK IN: follow an external clock (24 ppqn) -> tempo; Start/Stop/Continue drive the transport */
static int clk_in, clk_live; static float clk_bpm; static float mdx[NTRK], mdy[NTRK];   /* mdx/mdy: stick per track from MIDI CC 15 / 16 (0 = centred, no override) */
static void midi_follow(void) {
  MidiMsg m;
  while (midi_pop(&m)) { if (m.dir != MIDI_IN) continue;
    int st = m.b[0] & 0xF0, ch = m.b[0] & 0x0F;   /* channels 1..5 = tracks KICK..SUB */
    if (st >= 0x80 && st <= 0xB0 && m.len >= 3 && ch < NTRK) {
      if (st == 0x90 && m.b[2] > 0) { if (!E.mute[ch]) eng_note(ch, m.b[1], m.b[2]); }
      else if (st == 0x80 || st == 0x90) eng_note_off(ch);
      else if (st == 0xB0) { int v = m.b[2];
        if (m.b[1] == 10) E.cut[ch] = 80.0f * powf(200.0f, v / 127.0f);                       /* CC10: track filter cutoff, 80 Hz .. 16 kHz (top = open) */
        else if (m.b[1] == 15) mdx[ch] = abs(v - 64) <= 1 ? 0 : (v - 64) / 63.5f;                 /* CC15: stick X */
        else if (m.b[1] == 16) mdy[ch] = abs(v - 64) <= 1 ? 0 : -(v - 64) / 63.5f; }            /* CC16: stick Y (high value = up) */
      continue; }
    if (!clk_in) continue;
    if (m.b[0] == 0xFA) { E.playing = 1; eng_resync(); } else if (m.b[0] == 0xFB) E.playing = 1; else if (m.b[0] == 0xFC) E.playing = 0; }
  clk_live = 0; if (!clk_in) return;
  ClockStat c; midi_get_clock(MIDI_IN, &c);
  if (c.have && midi_now() - c.last_t < 0.5 && c.bpm >= 30 && c.bpm <= 300) { clk_live = 1; clk_bpm = clk_bpm < 1 ? (float)c.bpm : clk_bpm + ((float)c.bpm - clk_bpm) * 0.25f; E.bpm = clk_bpm; }
  else clk_bpm = 0; }
static float resp_ms = 90; static int stick_hold = 1; static int settingsOn, srow, led_user = 1;   /* stick response time (one-pole smoothing), rows: 0 response, 1 video style, 2 stick hold, 3 sidechain, 4 compressor, 5 LED ring */
static void settings_save(void) { FILE *f = fopen("settings.cfg", "w"); if (f) { fprintf(f, "resp=%d\nvfx=%d\nled=%d\nhold=%d\ngt=%d\nsc=%d\ncp=%d\ngd=%d\nga=%d\ngo=%d\ngr=%d\ngs=%d\ngm=%d\ngc=%d\ngp=%d\ngu=%d\nmc=%d\n", (int)resp_ms, vfx, led_user, stick_hold, E.gen_style, E.sidechain, E.comp, E.gen_density, E.gen_accent, E.gen_octs, E.gen_root, E.gen_scale, E.gen_mut, E.gen_scope, E.gen_poly, E.gen_rush, clk_in); fclose(f); } }
static void settings_load(void) { FILE *f = fopen("settings.cfg", "r"); if (!f) return; char k[32]; int v;
  while (fscanf(f, "%31[^=]=%d\n", k, &v) == 2) { if (!strcmp(k, "resp")) resp_ms = (float)(v < 0 ? 0 : v > 400 ? 400 : v); else if (!strcmp(k, "vfx")) vfx = (v < 0 || v > 2) ? 0 : v; else if (!strcmp(k, "led")) led_user = v != 0; else if (!strcmp(k, "hold")) stick_hold = v != 0;
    else if (!strcmp(k, "gt")) E.gen_style = v < 0 || v > 6 ? 0 : v; else if (!strcmp(k, "sc")) E.sidechain = v < 0 ? 0 : v > 100 ? 100 : v; else if (!strcmp(k, "cp")) E.comp = v < 0 ? 0 : v > 100 ? 100 : v;
    else if (!strcmp(k, "gd")) E.gen_density = v < 0 ? 0 : v > 100 ? 100 : v; else if (!strcmp(k, "ga")) E.gen_accent = v < 0 ? 0 : v > 100 ? 100 : v; else if (!strcmp(k, "go")) E.gen_octs = v < 1 ? 1 : v > 3 ? 3 : v;
    else if (!strcmp(k, "gr")) E.gen_root = ((v % 12) + 12) % 12; else if (!strcmp(k, "gs")) E.gen_scale = v < 0 || v > 5 ? 0 : v; else if (!strcmp(k, "gm")) E.gen_mut = v < 5 ? 5 : v > 80 ? 80 : v; else if (!strcmp(k, "gc")) E.gen_scope = v < 0 || v > 2 ? 0 : v; else if (!strcmp(k, "gp")) E.gen_poly = v != 0; else if (!strcmp(k, "gu")) E.gen_rush = v < 0 ? 0 : v > 100 ? 100 : v; else if (!strcmp(k, "mc")) clk_in = v != 0; }
  fclose(f); led_off = !led_user; }
static void settings_adjust(int d, double now) {
  if (srow == 0) { resp_ms += d * 10; if (resp_ms < 0) resp_ms = 0; if (resp_ms > 400) resp_ms = 400; }
  else if (srow == 1) { vfx = (vfx + 3 + d) % 3; vfxT = now; }
  else if (srow == 2) stick_hold = !stick_hold;
  else if (srow == 3) { E.sidechain += d * 5; if (E.sidechain < 0) E.sidechain = 0; if (E.sidechain > 100) E.sidechain = 100; }
  else if (srow == 4) { E.comp += d * 5; if (E.comp < 0) E.comp = 0; if (E.comp > 100) E.comp = 100; }
  else if (srow == 6) { clk_in = !clk_in; clk_bpm = 0; }
  else { led_user = !led_user; led_off = !led_user; if (led_off) led_shutdown(); }
  settings_save();
}
static void draw_settings(Gfx *g, uint32_t white, float hue) {
  uint32_t dim = rgba(150, 150, 150, 255), hi = hsl(hue, 0.9f, 0.65f, 1); char b[64];
  g_rect(g, 0, 0, SW, SH, rgba(0, 0, 0, 245)); g_textb(g, 320, 12, "SETTINGS", white, 1);
  static const char *N[7] = { "STICK RESPONSE", "VIDEO STYLE", "STICK HOLD", "SIDECHAIN", "COMPRESSOR", "LED RING", "MIDI CLOCK IN" };
  for (int i = 0; i < 7; i++) { int y = 52 + i * 40; uint32_t c = i == srow ? hi : dim;
    snprintf(b, sizeof b, "%c %s", i == srow ? '>' : ' ', N[i]); g_textb(g, 40, y, b, c, 0);
    if (i == 0) { snprintf(b, sizeof b, resp_ms < 1 ? "RAW" : "%d ms", (int)resp_ms); g_textb(g, 600, y, b, c, 2); g_rect(g, 64, y + 28, 512, 5, rgba(45, 45, 45, 255)); g_rect(g, 64, y + 28, (int)(512 * resp_ms / 400), 5, c); }
    else if (i == 1) g_textb(g, 600, y, VFXN[vfx], c, 2); else if (i == 2) g_textb(g, 600, y, stick_hold ? "ON" : "OFF", c, 2);
    else if (i == 3) { snprintf(b, sizeof b, "%d%%", E.sidechain); g_textb(g, 600, y, b, c, 2); } else if (i == 4) { snprintf(b, sizeof b, "%d%%", E.comp); g_textb(g, 600, y, b, c, 2); } else if (i == 5) g_textb(g, 600, y, led_user ? "ON" : "OFF", c, 2);
    else { if (!clk_in) snprintf(b, sizeof b, "OFF"); else if (clk_live) snprintf(b, sizeof b, "LOCKED %.1f", clk_bpm); else snprintf(b, sizeof b, "WAITING"); g_textb(g, 600, y, b, c, 2); } }
  snprintf(b, sizeof b, "LAST BUTTON: %s", lastbtn); g_textb(g, 40, 340, b, rgba(255, 45, 0, 255), 0);
  g_textb(g, 320, 390, "U/D select   L/R change", white, 1); g_textb(g, 320, 430, "Menu / Start = back  (any button = test)", dim, 1);
}
static const char *RROOT[12] = { "F", "F#", "G", "G#", "A", "A#", "B", "C", "C#", "D", "D#", "E" }, *RSCALE[6] = { "MINOR", "PHRYGIAN", "HARM MINOR", "MIN PENT", "DORIAN", "MAJOR" }, *RSCOPE[3] = { "LINES", "LINES+SOUNDS", "SOUNDS" };
static int clampi_(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void clamp_cursor(void); static void snap(int t);
enum { RR_STYLE, RR_DENS, RR_ACC, RR_RUSH, RR_OCT, RR_ROOT, RR_SCALE, RR_MUT, RR_SCOPE, RR_POLY, RR_LEN, RR_SPEED, RR_GRID, RR_N };
static void rand_adjust(int d) {
  switch (rrow) {
    case RR_STYLE: E.gen_style = (E.gen_style + 7 + d) % 7; break;
    case RR_DENS: E.gen_density = clampi_(E.gen_density + 5 * d, 0, 100); break;
    case RR_ACC: E.gen_accent = clampi_(E.gen_accent + 5 * d, 0, 100); break;
    case RR_RUSH: E.gen_rush = clampi_(E.gen_rush + 10 * d, 0, 100); break;
    case RR_OCT: E.gen_octs = clampi_(E.gen_octs + d, 1, 3); break;
    case RR_ROOT: E.gen_root = (E.gen_root + 12 + d) % 12; break;
    case RR_SCALE: E.gen_scale = (E.gen_scale + 6 + d) % 6; break;
    case RR_MUT: E.gen_mut = clampi_(E.gen_mut + 5 * d, 5, 80); break;
    case RR_SCOPE: E.gen_scope = (E.gen_scope + 3 + d) % 3; break;
    case RR_POLY: E.gen_poly = !E.gen_poly; break;
    case RR_LEN: E.len[cur] = clampi_((d > 0 ? E.len[cur] / 4 * 4 + 4 : (E.len[cur] - 1) / 4 * 4), 4, NSTEP); clamp_cursor(); break;   /* 4, 8, 12, 16 */
    case RR_SPEED: E.rate_i[cur] = clampi_(E.rate_i[cur] + d, 0, 4); break;
    default: { int u = E.unit[cur] < 1 ? 1 : E.unit[cur]; if (d < 0 && u > 1) E.unit[cur] = u / 2; if (d > 0 && u < 16) { E.unit[cur] = u * 2; snap(cur); eng_quantize(cur); } ecur = ecur / E.unit[cur] * E.unit[cur]; } }
  settings_save();
}
static void draw_random(Gfx *g, uint32_t white, float hue) {
  uint32_t dim = rgba(150, 150, 150, 255), hi = hsl(hue, 0.9f, 0.65f, 1), col = hsl(TRK_HUE[cur], 0.85f, 0.58f, 1); char b[64];
  g_rect(g, 0, 0, SW, SH, rgba(0, 0, 0, 246)); snprintf(b, sizeof b, "RHYTHM / RANDOM  %s", TRK_NAME[cur]); g_textb(g, 320, 4, b, col, 1);
  static const char *N[RR_N] = { "STYLE", "DENSITY", "ACCENT %", "RUSH %", "OCTAVES", "ROOT", "SCALE", "MUTATE %", "SCOPE", "POLYMETER", "LENGTH", "SPEED", "GRID" };
  for (int i = 0; i < RR_N; i++) { int y = 24 + i * 20 + (i >= RR_LEN ? 5 : 0); uint32_t c = i == rrow ? hi : (i >= RR_LEN ? A(col, 190) : dim);
    snprintf(b, sizeof b, "%c %s%s", i == rrow ? '>' : ' ', N[i], (i >= RR_OCT && i <= RR_SCALE) ? " (SUB)" : (i >= RR_LEN ? " (track)" : "")); g_textb(g, 24, y, b, c, 0);
    switch (i) { case RR_STYLE: snprintf(b, sizeof b, "%s", eng_style_name(E.gen_style)); break; case RR_DENS: snprintf(b, sizeof b, "%d", E.gen_density); break; case RR_ACC: snprintf(b, sizeof b, "%d", E.gen_accent); break; case RR_RUSH: snprintf(b, sizeof b, "%d", E.gen_rush); break;
      case RR_OCT: snprintf(b, sizeof b, "%d", E.gen_octs); break; case RR_ROOT: snprintf(b, sizeof b, "%s", RROOT[E.gen_root % 12]); break; case RR_SCALE: snprintf(b, sizeof b, "%s", RSCALE[E.gen_scale]); break; case RR_MUT: snprintf(b, sizeof b, "%d", E.gen_mut); break;
      case RR_SCOPE: snprintf(b, sizeof b, "%s", RSCOPE[E.gen_scope]); break; case RR_POLY: snprintf(b, sizeof b, "%s", E.gen_poly ? "RATIOS 4/8/12/16" : "OFF"); break;
      case RR_LEN: snprintf(b, sizeof b, "%d steps", E.len[cur]); break; case RR_SPEED: snprintf(b, sizeof b, "%s", RATEN[E.rate_i[cur]]); break; default: snprintf(b, sizeof b, "G%d  (1/%d)", 16 / (E.unit[cur] < 1 ? 1 : E.unit[cur]), 64 / (E.unit[cur] < 1 ? 1 : E.unit[cur])); }
    g_textb(g, 616, y, b, c, 2); }
  for (int t = 0; t < NTRK; t++) { int y0 = 292 + t * 17; uint32_t tcol = hsl(TRK_HUE[t], 0.85f, 0.58f, 1); g_text(g, 24, y0 + 2, TRK_NAME[t], 1, t == cur ? tcol : A(tcol, 120), 0);
    snprintf(b, sizeof b, "L%d %s G%d", E.len[t], RATEN[E.rate_i[t]], 16 / (E.unit[t] < 1 ? 1 : E.unit[t])); g_text(g, 72, y0 + 2, b, 1, t == cur ? white : dim, 0);
    for (int s = 0; s < NCELL; s++) { int x = 232 + s * 6, v = E.pat[t][s], head = E.playing && E.tstep[t] == s, h = !v ? 2 : t == TK_SUB ? 3 + (int)((eng_sub_semis(v) + 12) * 0.3f) : v == 2 ? 14 : 8;
      if (s >= E.len[t] * SUBDIV) continue; g_rect(g, x, y0 + 14 - h, 4, h, head ? white : (v ? (E.mute[t] ? dim : tcol) : A(dim, 110))); } }
  g_textb(g, 320, 380, "U/D row   L/R change   L1/R1 track", white, 1); g_textb(g, 320, 408, "B NEW TUNE   Y LINE   X MUTATE", hi, 1); g_textb(g, 320, 438, "Select / A / Menu = back   Start = settings", dim, 1);
}
/* ---------- intro: minimalist industrial. A logo.bmp next to the binary (your own logo / image) is shown if present, otherwise the ED SATURA wordmark ---------- */
#define INTRO_SECS 3.0
static uint32_t *logoPx; static int logoW, logoH;
static void logo_load(void) {
  SDL_Surface *s = SDL_LoadBMP("logo.bmp"); if (!s) return; SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0); SDL_FreeSurface(s); if (!c) return;
  logoW = c->w; logoH = c->h; logoPx = malloc((size_t)logoW * logoH * 4); for (int y = 0; y < logoH; y++) memcpy(logoPx + y * logoW, (uint8_t *)c->pixels + y * c->pitch, logoW * 4); SDL_FreeSurface(c);
}
static void draw_intro(Gfx *g, double t) {
  uint32_t white = rgba(255, 255, 255, 255), dim = rgba(150, 150, 150, 255), hot = rgba(255, 45, 0, 255); char b[64]; float k = (float)(t / INTRO_SECS); if (k > 1) k = 1;
  g_clear(g, rgba(0, 0, 0, 255)); g_textfx(t < 0.5 ? 0.9f : 0.15f);
  /* frame, registration marks, centre lines */
  g_frame(g, 20, 20, 600, 440, 1, rgba(255, 255, 255, 90));
  for (int i = 0; i < 4; i++) { int x = i & 1 ? 620 : 20, y = i & 2 ? 460 : 20, dx = i & 1 ? -1 : 1, dy = i & 2 ? -1 : 1; g_rect(g, x, y, 22 * dx > 0 ? 22 : 1, 3, white); g_rect(g, dx > 0 ? x : x - 22, y + (dy > 0 ? 0 : -3), 22, 3, white); g_rect(g, dx > 0 ? x : x - 3, dy > 0 ? y : y - 22, 3, 22, white); }
  g_line(g, 320, 20, 320, 70, 1, rgba(255, 255, 255, 120)); g_line(g, 320, 410, 320, 460, 1, rgba(255, 255, 255, 120));
  /* the mark: the user's logo.bmp, or the wordmark */
  if (logoPx) { float sc = fminf(420.0f / logoW, 200.0f / logoH); int w = (int)(logoW * sc), h = (int)(logoH * sc), x0 = 320 - w / 2, y0 = 215 - h / 2;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint32_t c = logoPx[(int)(y / sc) * logoW + (int)(x / sc)]; g->px[(y0 + y) * SW + x0 + x] = 0xFF000000 | (c & 0xFFFFFF); } }
  else { int w = g_textw("ED SATURA", 5); g_text(g, 320 - w / 2, 150, "ED SATURA", 5, white, 0); g_rect(g, 320 - w / 2, 148, w, 3, white); g_rect(g, 320 - w / 2, 240, (int)(w * fminf(1, k * 1.6f)), 3, hot); }
  g_text(g, 320, 300, "GLITCH-POP", 2, white, 1); g_text(g, 320, 332, "LIVE  DRUM AND BASS  INSTRUMENT", 1, dim, 1);
  snprintf(b, sizeof b, "RG40XX V    %d BPM    64 CELLS / BAR    5 TRACKS", (int)(E.bpm + 0.5f)); g_text(g, 320, 420, b, 1, dim, 1);
  g_rect(g, 140, 395, 360, 2, rgba(255, 255, 255, 60)); g_rect(g, 140, 395, (int)(360 * k), 2, white);   /* progress */
  if (t > INTRO_SECS - 0.4) { int a = (int)(255 * (t - (INTRO_SECS - 0.4)) / 0.4); for (int i = 0; i < SW * SH; i++) g->px[i] = mixpx(g->px[i], 0xFF000000, a > 255 ? 255 : a); }
}
static void draw_ui(Gfx *g, double t) {
  float D = E.destr, hue = 190 - 190 * D; g_clear(g, rgba(0, 0, 0, 255)); gt = t; trail_push(t); stickAct = liveMag > 0.12f ? 1.0f : stickAct * 0.85f;
  for (int k = 0; k < GT_N; k++) ge[k] *= 0.80f;
  if (E.freeze) gl_add(GT_TEAR, 0.03f); if (E.tapestop) gl_add(GT_RGB, 0.03f); if (E.roll) { gl_add(GT_BLOCK, 0.035f); gl_add(GT_NOISE, 0.003f); } if (E.reverse) gl_add(GT_INV, 0.03f);
  if (E.stut_on) gl_add(GT_NOISE, 0.003f * (1 + D));
  float Gall = Gnow(D);
  uint32_t white = rgba(255, 255, 255, 255), dim = rgba(150, 150, 150, 255), faint = rgba(70, 70, 70, 255);
  g_textfx(helpOn ? 0.08f : 0.1f + fminf(1.0f, Gall) * 0.45f);
  bg_wave(g, hue);
  if (rec.state != REC_IDLE) gesture_path(g, 420, 252, 150, 2, rgba(255, 255, 255, 50));
  char b[96], sub[24];
  { char tt[16] = "GLITCH-POP"; corrupt(tt, Gall); g_text(g, 24, 14, tt, 2, white, 0); }
  snprintf(b, sizeof b, "%d BPM", (int)(E.bpm + 0.5f)); g_text(g, 616, 14, b, 2, white, 2); g_text(g, 616, 48, clk_live ? (E.playing ? "EXT PLAY" : "EXT STOP") : E.playing ? "PLAY" : "STOP", 1, E.playing ? dim : rgba(255, 90, 70, 255), 2);
  for (int tr = 0; tr < NTRK; tr++) {
    int y = 62 + tr * 49; uint32_t col = hsl(TRK_HUE[tr], 0.85f, 0.58f, 1); int selr = tr == cur; uint32_t tc = selr ? col : A(col, 120);
    g_rect(g, 8, y + 1, selr ? 6 : 3, 44, selr ? col : A(col, 170));   /* every track has its coloured tab; the selected one is wider */
    { uint32_t nm = E.mute[tr] ? faint : (selr ? col : hsl(TRK_HUE[tr], 0.8f, 0.62f, 0.85f));   /* track name: bold, full colour */
      if (selr) { g_rect(g, 22, y + 2, g_textw(TRK_NAME[tr], 2) + 6, 25, E.mute[tr] ? faint : white); nm = E.mute[tr] ? dim : rgba(0, 0, 0, 255); }   /* the selected track: inverted label */
      g_text(g, 25, y, TRK_NAME[tr], 2, nm, 0); } if (E.mute[tr]) g_text(g, 112, y + 29, "MUTE", 1, rgba(255, 45, 0, 255), 0);
    const Bank *bk = &BANK[tr]; snprintf(b, sizeof b, "%s", bk->s[E.sel[tr]].name); g_text(g, 24, y + 29, b, 1, selr ? white : dim, 0);   /* sample */
    { uint32_t hot = rgba(255, 45, 0, 255); int nd = E.len[tr] != NSTEP || E.rate_i[tr] != 2 || E.unit[tr] == 1 || (selr && gridShow > 0);   /* sample number, length, speed, grid */
      snprintf(b, sizeof b, "%d/%d  L%d %s  G%d", E.sel[tr] + 1, bk->n, E.len[tr], RATEN[E.rate_i[tr]], 16 / (E.unit[tr] < 1 ? 1 : E.unit[tr])); g_text(g, 112, y + 2, b, 1, nd ? hot : dim, 0); }
    filt_curve(g, 158, y + 17, 50, 27, E.cut[tr], E.res[tr], (selr && layer == 5) ? rgba(255, 45, 0, 255) : A(tc, 200), 0);   /* cutoff + resonance, drawn */
    vol_bar(g, 214, y + 3, 10, 41, E.vol[tr], (selr && volShow > 0) ? rgba(255, 45, 0, 255) : A(tc, 200), 0);   /* track volume, drawn */
    if (E.pending[tr] && pendPreset[tr] >= 0) { snprintf(b, sizeof b, ">%s", eng_pattern_name(tr, pendPreset[tr])); g_text(g, 112, y + 15, b, 1, rgba(255, 45, 0, 255), 0); }
    { float dsT = E.tds[tr]; if (dsT > 0.02f) g_rect(g, 24, y + 47, (int)(100 * dsT), 2, hsl(60 - 60 * dsT, 1, 0.55f, 1)); }   /* destruction of this track */
    uint32_t fl = E.hitflash[tr]; static uint32_t lastfl[NTRK]; static double flt[NTRK]; if (fl != lastfl[tr]) { lastfl[tr] = fl; flt[tr] = t;
      if (tr == TK_KICK) { gl_add(GT_INV, 0.10f); gl_add(GT_TEAR, 0.05f); if (flashE < 0.18f) flashE = 0.18f; shakeE += 0.35f; }
      else if (tr == TK_SUB) { gl_add(GT_TEAR, 0.12f); gl_add(GT_RGB, 0.04f); shakeE += 0.55f; }
      else if (tr == TK_DRUM) { gl_add(GT_INV, 0.06f); gl_add(GT_RGB, 0.03f); shakeE += 0.15f; }
      else gl_add(GT_RGB, 0.02f); } float fk = (float)fmax(0, 1 - (t - flt[tr]) * 6);
    for (int s = 0; s < NCELL; s++) {   /* grille 1/64: 64 cellules, 4 par pas */
      int x = 236 + s * 6, v = E.pat[tr][s], head = E.playing && E.tstep[tr] == s; uint32_t c = E.mute[tr] ? faint : (v ? tc : faint);
      if (s >= E.len[tr] * SUBDIV) { if (s % SUBDIV == 0) g_rect(g, x + 1, y + 42, 4, 2, A(faint, 110)); continue; }
      int h = !v ? 3 : tr == TK_SUB ? 6 + (int)((eng_sub_semis(v) + 12) * 0.8f) : v == 2 ? 36 : 20;
      if (head) { g_rect(g, x + 2, y, 1, 46, rgba(255, 45, 0, 120)); c = rgba(255, 45, 0, 255); if (v) h += 4; }   /* the playhead is the one accent colour */
      g_rect(g, x, y + 44 - h, 4, h, c); if (head && v) g_rect(g, x, y + 44 - h, 4, 2, g_over(c, A(white, 140 + (int)(fk * 100))));
      if (s % 16 == 0) g_rect(g, x + 1, y - 5, 2, 2, dim); else if (s % 4 == 0) g_rect(g, x + 1, y - 4, 2, 1, faint);
      if (selr && s == ecur) { g_frame(g, x - 2, y - 3, 8, 52, 1, layer == 1 ? white : A(white, 100)); if (layer == 1) { if (tr == TK_SUB) snprintf(b, sizeof b, v ? "%+d" : "-", eng_sub_semis(v)); else snprintf(b, sizeof b, "%s", v == 2 ? "ACC" : v ? "1" : "-"); g_text(g, x + 2, y - 14, b, 1, white, 1); } }
    }
  }
  /* stutter: gros affichage de la tranche */
  char sl[16]; fmt_slice(sl, sizeof sl, sub, sizeof sub); uint32_t sc = E.stut_on ? hsl(hue, 0.9f, 0.62f, 1) : faint;
  g_text(g, 24, 318, E.stut_on ? sl : "--", 5, sc, 0); if (sub[0]) g_text(g, 24, 366, sub, 1, dim, 0);
  snprintf(b, sizeof b, "PITCH %+d", (int)(E.semis + (E.semis < 0 ? -0.5f : 0.5f))); g_text(g, 24, 392, b, 1, E.stut_on ? white : faint, 0);
  { float Dc = E.tds[cur]; if (Dc > 0.004f) snprintf(b, sizeof b, "DIRTY LPF %d HZ", (int)eng_dirty_fc(Dc)); else snprintf(b, sizeof b, "DIRTY LPF OPEN"); g_text(g, 24, 412, b, 1, Dc > 0.5f ? rgba(255, 100, 70, 255) : (Dc > 0.02f ? white : faint), 0); }
  snprintf(b, sizeof b, "%s%s%s%s", E.freeze ? "FREEZE  " : "", E.tapestop ? "TAPE  " : "", E.roll ? "ROLL  " : "", E.reverse ? "REV" : ""); g_text(g, 150, 392, b, 1, rgba(255, 45, 0, 255), 0);
  if (layer == 5 || (layer == 4 && fxFiltShow > 0)) {   /* R2 (or L2 + stick): one XY graph, cutoff horizontal, resonance vertical */
    uint32_t tcol = hsl(TRK_HUE[cur], 0.85f, 0.58f, 1), mag = rgba(255, 45, 0, 255);
    g_rect(g, 12, 308, 410, 116, rgba(0, 0, 0, 232)); g_frame(g, 12, 308, 410, 116, 1, A(tcol, 160)); g_text(g, 22, 314, TRK_NAME[cur], 2, tcol, 0);
    filt_curve(g, 22, 336, 390, 80, E.cut[cur], E.res[cur], mag, 1);
    snprintf(b, sizeof b, E.cut[cur] >= 8000 ? "CUTOFF open" : E.cut[cur] >= 1000 ? "CUTOFF %.1fk" : "CUTOFF %.0f", E.cut[cur] >= 1000 ? E.cut[cur] / 1000 : E.cut[cur]); g_text(g, 130, 316, b, 1, mag, 0);
    snprintf(b, sizeof b, "RES %d%%", (int)(E.res[cur] / 0.9f * 100 + 0.5f)); g_text(g, 280, 316, b, 1, mag, 0); g_text(g, 352, 316, "LADDER 24dB", 1, rgba(255, 255, 255, 255), 0);
  } else if (gridShow > 0 && layer == 0) {   /* A held: the grid of this track */
    uint32_t tcol = hsl(TRK_HUE[cur], 0.85f, 0.58f, 1), mag = rgba(255, 45, 0, 255); int u = E.unit[cur] < 1 ? 1 : E.unit[cur];
    g_rect(g, 12, 308, 410, 116, rgba(0, 0, 0, 232)); g_frame(g, 12, 308, 410, 116, 1, A(tcol, 160)); g_text(g, 22, 314, TRK_NAME[cur], 2, tcol, 0);
    snprintf(b, sizeof b, "GRID %d / BEAT  (1/%d)", 16 / u, 64 / u); g_text(g, 130, 318, b, 1, mag, 0);
    for (int c = 0; c < NCELL; c++) { int x = 24 + c * 6, on = c % u == 0; g_rect(g, x, on ? 340 : 360, on ? 4 : 2, on ? 44 : 4, on ? (c % 16 == 0 ? mag : A(mag, 170)) : A(rgba(150, 150, 150, 255), 160)); }
    g_text(g, 22, 396, "L/R finer / coarser", 1, rgba(150, 150, 150, 255), 0); g_text(g, 200, 396, "release = mute", 1, rgba(150, 150, 150, 255), 0);
  } else if (volShow > 0 && layer == 0) {   /* B held: the track volume, big, in the main window */
    uint32_t tcol = hsl(TRK_HUE[cur], 0.85f, 0.58f, 1), yel = rgba(255, 45, 0, 255);
    g_rect(g, 12, 308, 410, 116, rgba(0, 0, 0, 232)); g_frame(g, 12, 308, 410, 116, 1, A(tcol, 160)); g_text(g, 22, 314, TRK_NAME[cur], 2, tcol, 0);
    vol_bar(g, 22, 336, 390, 30, E.vol[cur], yel, 1); snprintf(b, sizeof b, "VOLUME %d%%", (int)(E.vol[cur] * 100 + 0.5f)); g_text(g, 22, 376, b, 2, rgba(255, 255, 255, 255), 0);
    g_text(g, 22, 400, "U/D adjust", 1, rgba(150, 150, 150, 255), 0);
  }
  /* stick: anneau fin */
  float cx = 432, cy = 360, R = 70, r = hypotf(E.sx, E.sy); uint32_t col_rec = rgba(255, 45, 0, 255);   /* the stick trace lives in the cylinder, whose centre it shares */
  { static const char *HT[6][2] = { { "B+U/D vol  A mute/grid  X mutate  Y new", "L/R sample U/D trk L1/R1 cursor L2 fx R2" },
      { "B set  A erase  X new  Y undo", "L/R shift 1/16  L2/R2 rush  L1/R1 len" },
      { "B mute X solo A all Y sync L2/R2 rush", "U/D BPM  L/R pattern  L1/R1 /4 /2 x1 x2 x4" }, { "", "" },
      { "B FREEZE  A TAPE-STOP  X ROLL  Y REV", "STICK = FILTER (experimental)" }, { "STICK or L/R = cutoff, U/D = resonance", "A reset   (stutter control paused)" } };
    if (layer == 1) g_text(g, 24 + g_textw("GLITCH-POP", 2) + 12, 22, "EDIT", 1, rgba(255, 70, 70, 255), 0); else if (layer == 2) g_text(g, 24 + g_textw("GLITCH-POP", 2) + 12, 22, "ACTIONS", 1, rgba(255, 255, 255, 255), 0); else if (layer == 4) g_text(g, 24 + g_textw("GLITCH-POP", 2) + 12, 22, "FX", 1, rgba(255, 45, 0, 255), 0); else if (layer == 5) g_text(g, 24 + g_textw("GLITCH-POP", 2) + 12, 22, "FILTER", 1, rgba(255, 45, 0, 255), 0);
    g_textb(g, 24, 426, HT[layer][0], layer ? white : dim, 0); g_textb(g, 24, 450, HT[layer][1], layer ? white : dim, 0); }
  if (quitProg > 0.12f) { g_rect(g, 220, 440, (int)(200 * quitProg), 4, rgba(255, 255, 255, 255)); g_text(g, 320, 420, "QUITTING...", 1, rgba(255, 255, 255, 255), 1); }
  if (clearProg > 0) { g_rect(g, 24, 38, (int)(200 * clearProg), 3, rgba(255, 70, 70, 255)); g_text(g, 232, 34, "CLEARING TRACK", 1, rgba(255, 90, 90, 255), 0); }
  if (helpOn) {
    g_rect(g, 0, 0, SW, SH, rgba(0, 0, 0, 245)); g_textb(g, 320, 8, "GLITCH-POP  HELP", white, 1);
    static const char *H[] = { "STICK: X slice  Y pitch  radius=dirty LPF", "Click: hold=REC release=loop  tap=reset",
      "BASE  U/D track  L/R sample  L1/R1 cursor", "  B+U/D volume  A tap=mute  hold=grid L/R", "  Y new random line   X mutate it",
      "L2 + B/A/X/Y fx   L2 + stick = FILTER", "R2 + STICK = FILTER  A reset",
      "SELECT = EDIT  B set A erase Y undo", " L/R shift 1/16  U/D value  L1/R1 length", " L2 rush x4  R2 rush x2  X new line",
      "START = ACTIONS (alone = play/stop)", " B mute X solo A all Y sync  U/D BPM", " L/R pattern  L1/R1 speed /4../x4  L2/R2 RUSH",
      "Select TAP = RHYTHM page  Start+Menu SETT.", "Start+Select 1 s = quit" };
    for (unsigned i = 0; i < sizeof H / sizeof *H; i++) g_textb(g, 40, 42 + i * 28, H[i], (!strncmp(H[i], "SELECT", 6) || !strncmp(H[i], "START", 5) || !strncmp(H[i], "L2", 2) || !strncmp(H[i], "R2", 2) || i == 0) ? hsl(hue, 0.9f, 0.65f, 1) : white, 0);
  }
  if (settingsOn) draw_settings(g, white, hue); else if (randOn) draw_random(g, white, hue);
  if (helpOn || settingsOn || randOn) { } else if (vfx == 0) post_orig(g, D, 0); else if (vfx == 1) post_glitch(g, D); else { post_glitch(g, D); post_orig(g, D, 1); }
  /* secousse de basse (DnB) et flash photo */
  static uint32_t *sk; if (!sk) sk = malloc(SW * SH * 4);
  if (shakeE > 0.06f) { int dx = (int)((frnd() - 0.5f) * shakeE * 20), dy = (int)((frnd() - 0.5f) * shakeE * 12); if (dx || dy) { memcpy(sk, g->px, SW * SH * 4);
      for (int y = 0; y < SH; y++) { int sy = (y - dy + SH) % SH; for (int x = 0; x < SW; x++) { int sx = (x - dx + SW) % SW; g->px[y * SW + x] = sk[sy * SW + sx]; } } } }
  if (flashE > 0.05f) { if (flashE > 0.85f) for (int i = 0; i < SW * SH; i++) g->px[i] ^= 0x00FFFFFF;   /* négatif photo à l'éclair */
    int a = (int)(flashE * 215); for (int i = 0; i < SW * SH; i++) g->px[i] = mixpx(g->px[i], 0xFFFFFFFF, a); }
  flashE *= 0.6f; shakeE *= 0.78f;
  gesture_front(g, cx, cy, R, t);   /* the stick trace itself now lives on the ring of each track */
  if (t - vfxT < 1.6) { snprintf(b, sizeof b, "VIDEO: %s", VFXN[vfx]); g_text(g, 320, 56, b, 2, rgba(255, 255, 255, 255), 1); }
}

/* ---------- commandes ---------- */
static void swap_sound(int d) { gl_add(GT_RGB, 0.35f); gl_add(GT_BLOCK, 0.3f); int n = BANK[cur].n; E.sel[cur] = (E.sel[cur] + n + d) % n; }   /* no preview */
static void snap(int t) { for (int k = 0; k < NCELL; k++) undo_[t][k] = E.pat[t][k]; }
static void do_undo(int t) {
  if (E.pending[t]) { E.pending[t] = 0; pendPreset[t] = -1; gl_add(GT_RGB, 0.4f); return; }   /* annule le motif en attente */
  for (int k = 0; k < NCELL; k++) { uint8_t a = E.pat[t][k]; E.pat[t][k] = undo_[t][k]; undo_[t][k] = a; } gl_add(GT_RGB, 0.5f);
}
static void clear_track(int t) { snap(t); for (int k = 0; k < NCELL; k++) E.pat[t][k] = 0; gl_all(0.8f); }
static float frnd2(void) { return frnd(); }
static void rand_sound(int t) { int n = BANK[t].n; if (n < 2) return; int s = E.sel[t]; while (s == E.sel[t]) s = rndi(n); E.sel[t] = s; }
static void do_new(int t) {   /* new random line (scope: 0 line, 1 line + sound, 2 sound only) */
  pendPreset[t] = -1; if (E.gen_scope != 2) { snap(t); eng_gen_new(t); } if (E.gen_scope != 0) rand_sound(t);
  gl_add(GT_TEAR, 0.4f); gl_add(GT_RGB, 0.2f); }
static void do_mutate(int t) {
  pendPreset[t] = -1; if (E.gen_scope != 2) { snap(t); eng_gen_mutate(t); } if (E.gen_scope != 0 && frnd() < 0.4f) rand_sound(t);
  gl_add(GT_RGB, 0.3f); gl_add(GT_INV, 0.2f); }
static void rand_track(int t) { do_new(t); }
static void queue_preset(int t, int dir) {   /* à la mesure si ça joue, tout de suite sinon */
  int idx = ((pendPreset[t] >= 0 ? pendPreset[t] : preset[t]) + dir + 8) & 7; snap(t);
  if (!E.playing) { eng_pattern_preset(t, idx); preset[t] = idx; pendPreset[t] = -1; } else { eng_queue_preset(t, idx); pendPreset[t] = idx; }
  gl_add(GT_NOISE, 0.08f);
}
static void edit_val(int t, int s, int d) {
  int v = E.pat[t][s];
  if (t == TK_SUB) { if (v == 0) v = 1; else { int s = eng_sub_semis(v) + d; if (s < -12) s = -12; if (s > 24) s = 24; v = eng_sub_v(s); } }
  else v = (v + d + 3) % 3;
  E.pat[t][s] = (uint8_t)v; gl_add(GT_NOISE, 0.05f);
}
static void clamp_cursor(void) { int l = E.len[cur] * SUBDIV; if (ecur >= l) ecur = l - 1; if (ecur < 0) ecur = 0; }
/* Couches pour jouer en direct sans changer de mode:
 *  base: haut/bas piste · gauche/droite son · L1/R1 curseur · B tenu = volume · A = mute (tenu + G/D = grille) · X mutation · Y nouvelle ligne
 *  Select (maintenu) = édition: B pose · A efface (long = piste) · X aléatoire · Y annule · haut/bas valeur · L1/R1 longueur
 *  Start (maintenu) = actions: B mute · X solo · A tout · Y resync · haut/bas BPM · gauche/droite motif · L1/R1 vitesse; seul = lecture/stop */
static void apply_input(uint32_t held, uint32_t pressed, double now, uint32_t *rep) {
  int sel = (held & B_SEL) != 0, stt = (held & B_START) != 0; static double repT[4], bT; static int repOn[4], bFired, bArmed, startUsed; static uint32_t pH;
  uint32_t dir[4] = { B_UP, B_DOWN, B_LEFT, B_RIGHT }, released = pH & ~held; pH = held;
  layer = (sel && stt) ? 3 : sel ? 1 : stt ? 2 : (held & B_L2) ? 4 : (held & B_R2) ? 5 : 0;
  uint32_t trig = pressed & (B_UP | B_DOWN | B_LEFT | B_RIGHT);
  static double lastP[4];
  for (int i = 0; i < 4; i++) { if ((pressed & dir[i]) && now - lastP[i] < 0.06) { trig &= ~dir[i]; pressed &= ~dir[i]; }   /* debounce */
    if (pressed & dir[i]) { lastP[i] = now; repT[i] = now + 0.35; repOn[i] = 1; } if (!(held & dir[i])) repOn[i] = 0;
    if (sel && i >= 2) repOn[i] = 0;   /* Select + left/right: exactly one step per press */
    if (repOn[i] && now >= repT[i]) { trig |= dir[i]; repT[i] = now + 0.11; } }
  if (pressed & B_START) startUsed = sel ? 1 : 0; if (pressed & B_SEL) startUsed = 1;
  static int selUsed; if (pressed & B_SEL) selUsed = 0; if (sel && (stt || (pressed & ~(B_SEL | B_MENU)))) selUsed = 1;   /* Select tapped alone = the RHYTHM / RANDOM page */
  if ((released & B_SEL) && !selUsed && !stt && !helpOn && !settingsOn) { randOn = !randOn; gl_all(0.25f); }
  if (stt && (pressed & ~(B_START | B_SEL | B_MENU))) startUsed = 1;
  if ((released & B_START) && !startUsed && !sel) { E.playing = !E.playing; if (E.playing) eng_resync(); gl_all(0.3f); }
  if (pressed & B_MENU) { if (stt) { settingsOn ^= 1; startUsed = 1; if (!settingsOn) settings_save(); gl_all(0.2f); } else if (settingsOn) settingsOn = 0; else if (randOn) randOn = 0; else if (sel) { randOn = 1; startUsed = 1; gl_all(0.2f); } else { helpOn ^= 1; gl_all(0.25f); } }
  if (settingsOn) {   /* settings page: captures the inputs (and shows the last button, to check the layout) */
    if (trig & B_UP) srow = (srow + 6) % 7; if (trig & B_DOWN) srow = (srow + 1) % 7; if (trig & B_LEFT) settings_adjust(-1, now); if (trig & B_RIGHT) settings_adjust(1, now);
    { static const char *BN[16] = { "B", "A", "X", "Y", "L1", "R1", "SELECT", "START", "MENU", "UP", "DOWN", "LEFT", "RIGHT", "L2", "R2", "L3 (STICK CLICK)" }; for (int i = 0; i < 16; i++) if (pressed & (1u << i)) snprintf(lastbtn, sizeof lastbtn, "%s", BN[i]); }
    if (pressed & B_START) { settingsOn = 0; startUsed = 1; settings_save(); }
    E.freeze = E.tapestop = E.roll = E.reverse = 0; return; }
  if (randOn) {   /* RANDOM page: edit generator settings; Y = new line, X = mutate */
    if (trig & B_UP) rrow = (rrow + RR_N - 1) % RR_N; if (trig & B_DOWN) rrow = (rrow + 1) % RR_N; if (trig & B_LEFT) rand_adjust(-1); if (trig & B_RIGHT) rand_adjust(1);
    if (pressed & B_L1) cur = (cur + NTRK - 1) % NTRK; if (pressed & B_R1) cur = (cur + 1) % NTRK; clamp_cursor();
    if (pressed & B_A) randOn = 0;   /* A = back */
    if (pressed & B_START) { randOn = 0; settingsOn = 1; startUsed = 1; }
    if (pressed & B_Y) do_new(cur); if (pressed & B_X) do_mutate(cur);
    if (pressed & B_B) { for (int k = 0; k < NTRK; k++) { snap(k); pendPreset[k] = -1; } eng_gen_all(); eng_resync(); gl_all(0.5f); }
    E.freeze = E.tapestop = E.roll = E.reverse = 0; return; }
  if (pressed & B_B) gl_add(GT_TEAR, 0.45f); if (pressed & B_A) gl_add(GT_RGB, 0.45f); if (pressed & B_X) gl_add(GT_BLOCK, 0.45f); if (pressed & B_Y) gl_add(GT_INV, 0.45f);
  if (pressed & B_SEL) gl_add(GT_INV, 0.2f);
  if (pressed & (B_UP | B_DOWN)) gl_add(GT_TEAR, 0.2f); if (pressed & (B_LEFT | B_RIGHT)) gl_add(GT_NOISE, 0.05f);
  /* A en édition: bref = efface le pas, maintenu 0,7 s = efface la piste */
  if (pressed & B_A) { bT = now; bFired = 0; bArmed = layer == 1; }
  clearProg = 0; if ((held & B_A) && bArmed && !bFired) { clearProg = (float)((now - bT) / 0.7); if (clearProg >= 1) { clear_track(cur); bFired = 1; clearProg = 0; } }
  if ((released & B_A) && bArmed && !bFired) { snap(cur); E.pat[cur][ecur] = 0; gl_add(GT_INV, 0.3f); }
  int len = E.len[cur] * SUBDIV;   /* cells */
  if (layer == 1) {
    { int u = SUBDIV, dr = (trig & B_RIGHT) ? 1 : (trig & B_LEFT) ? -1 : 0;   /* Select + Left/Right: shift the whole track by 1/16 (one step = 4 cells; the pattern wraps around) */
      if (dr) { snap(cur); uint8_t tmp[NCELL]; for (int k = 0; k < len; k++) tmp[((k + dr * u) % len + len) % len] = E.pat[cur][k]; for (int k = 0; k < len; k++) E.pat[cur][k] = tmp[k];
        ecur = ((ecur + dr * u) % len + len) % len; gl_add(GT_TEAR, 0.25f); } }
    if (pressed & B_L2) { snap(cur); int c0 = ecur / SUBDIV * SUBDIV; for (int c = 0; c < SUBDIV; c++) E.pat[cur][c0 + c] = (uint8_t)(c == SUBDIV - 1 ? 2 : 1); gl_add(GT_TEAR, 0.3f); }   /* rush x4 on the step */
    if (pressed & B_R2) { snap(cur); int c0 = ecur / SUBDIV * SUBDIV; for (int c = 0; c < SUBDIV; c++) E.pat[cur][c0 + c] = (uint8_t)(c % 2 == 0 ? (c ? 2 : 1) : 0); gl_add(GT_TEAR, 0.2f); }   /* rush x2 */
    if (trig & B_UP) edit_val(cur, ecur, 1); if (trig & B_DOWN) edit_val(cur, ecur, -1);
    if (pressed & B_B) { snap(cur); int v = E.pat[cur][ecur]; E.pat[cur][ecur] = v ? 0 : 1; }
    if (pressed & B_X) do_new(cur);
    if (pressed & B_Y) do_undo(cur);
    if (pressed & B_L1) { if (E.len[cur] > 4) E.len[cur] = (E.len[cur] - 1) / 4 * 4; clamp_cursor(); gl_add(GT_BLOCK, 0.2f); }   /* lengths in steps of 4: 4, 8, 12, 16 */
    if (pressed & B_R1) { if (E.len[cur] < NSTEP) E.len[cur] = E.len[cur] / 4 * 4 + 4; gl_add(GT_BLOCK, 0.2f); }
    E.freeze = E.tapestop = E.roll = E.reverse = 0;
  } else if (layer == 2) {
    if (pressed & B_B) E.mute[cur] ^= 1;                                                         /* mute / demute la piste choisie */
    if (pressed & B_X) { int solo = 1; for (int k = 0; k < NTRK; k++) if (k != cur && !E.mute[k]) solo = 0; if (E.mute[cur]) solo = 0;   /* solo, ou tout remettre si deja solo */
      for (int k = 0; k < NTRK; k++) E.mute[k] = solo ? 0 : (k != cur); gl_add(GT_TEAR, 0.2f); }
    if (pressed & B_A) { for (int k = 0; k < NTRK; k++) E.mute[k] = 0; gl_add(GT_RGB, 0.2f); }
    if (pressed & B_Y) { eng_resync(); gl_all(0.3f); }
    if (pressed & B_L2) { eng_rush(0, 18, 4, 40, 0.8f); gl_add(GT_TEAR, 0.4f); }   /* live snare rush, on the beat */
    if (pressed & B_R2) { eng_rush(1, 14, 8, 28, 0.8f); gl_add(GT_INV, 0.4f); }   /* live kick rush */
    if (!clk_live) { if (trig & B_UP) E.bpm = fminf(220, E.bpm + 1); if (trig & B_DOWN) E.bpm = fmaxf(60, E.bpm - 1); }   /* tempo belongs to the external clock when locked */
    if (pressed & B_RIGHT) queue_preset(cur, 1); if (pressed & B_LEFT) queue_preset(cur, -1);
    if ((pressed & B_L1) && E.rate_i[cur] > 0) { E.rate_i[cur]--; gl_add(GT_BLOCK, 0.2f); } if ((pressed & B_R1) && E.rate_i[cur] < 4) { E.rate_i[cur]++; gl_add(GT_BLOCK, 0.2f); }
    E.freeze = E.tapestop = E.roll = E.reverse = 0;
  } else if (layer == 3) {
    E.freeze = E.tapestop = E.roll = E.reverse = 0;
  } else if (layer == 5) {   /* R2 held: per-track filter pad. L/R cutoff, U/D resonance, A reset */
    if (trig & B_LEFT) E.cut[cur] = fmaxf(80, E.cut[cur] / 1.12f); if (trig & B_RIGHT) E.cut[cur] = fminf(16000, E.cut[cur] * 1.12f);
    if (trig & B_UP) E.res[cur] = fminf(0.9f, E.res[cur] + 0.05f); if (trig & B_DOWN) E.res[cur] = fmaxf(0, E.res[cur] - 0.05f);   /* one XY graph: cutoff = horizontal, resonance = vertical */
    if (pressed & B_A) eng_filter_reset(cur);
    E.freeze = E.tapestop = E.roll = E.reverse = 0;
  } else if (layer == 4) {   /* L2 held: the effects */
    E.freeze = (held & B_B) != 0; E.tapestop = (held & B_A) != 0; E.roll = (held & B_X) != 0; E.reverse = (held & B_Y) != 0;
  } else {   /* base: B held + U/D = track volume · A tap = mute, A held + L/R = grid · X mutate · Y new random line (physical labels) */
    int volH = (held & B_B) != 0, gridH = (held & B_A) != 0; volShow = volH ? 1.0f : 0.0f; gridShow = gridH ? 1.0f : 0.0f;
    static int bGUsed; if (pressed & B_A) bGUsed = 0;
    if (gridH) { int u = E.unit[cur] < 1 ? 1 : E.unit[cur];   /* hold A + L/R: grid of the track (finer / coarser) */
      if (trig & B_LEFT) { if (u > 1) E.unit[cur] = u / 2; bGUsed = 1; gl_add(GT_TEAR, 0.15f); ecur = ecur / E.unit[cur] * E.unit[cur]; }
      if (trig & B_RIGHT) { if (u < 16) { E.unit[cur] = u * 2; snap(cur); eng_quantize(cur); ecur = ecur / E.unit[cur] * E.unit[cur]; } bGUsed = 1; gl_add(GT_TEAR, 0.15f); } }
    if ((released & B_A) && !bGUsed) { E.mute[cur] ^= 1; gl_add(GT_TEAR, 0.2f); }
    if (volH) { if (trig & B_UP) E.vol[cur] = fminf(1.5f, E.vol[cur] + 0.05f); if (trig & B_DOWN) E.vol[cur] = fmaxf(0, E.vol[cur] - 0.05f); }
    else { if (pressed & B_UP) { cur = (cur + NTRK - 1) % NTRK; clamp_cursor(); } if (pressed & B_DOWN) { cur = (cur + 1) % NTRK; clamp_cursor(); } }
    { int jp = E.unit[cur] < 1 ? 1 : E.unit[cur]; if (pressed & B_L1) ecur = ((ecur / jp * jp) + len - jp) % len; if (pressed & B_R1) ecur = ((ecur / jp * jp) + jp) % len; }   /* base: L1/R1 move the cursor by one grid unit */
    if (!gridH && (trig & B_RIGHT)) swap_sound(1); if (!gridH && (trig & B_LEFT)) swap_sound(-1);   /* base: Left/Right change the sample */
    if (pressed & B_X) do_mutate(cur); if (pressed & B_Y) do_new(cur);
    E.freeze = E.tapestop = E.roll = E.reverse = 0;
  }
}

/* ---------- entrées matérielles ---------- */
static SDL_GameController *pad; static SDL_Joystick *joy;
static void open_pads(void) { for (int i = 0; i < SDL_NumJoysticks(); i++) { if (!pad && SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i); else if (!pad && !joy) joy = SDL_JoystickOpen(i); } }
static void audio_cb(void *u, Uint8 *s, int len) { eng_audio((float *)s, len / 8); }

/* ---------- rendu hors ligne (test): WAV 16 bits ---------- */
static int render(const char *path, double secs) {
  eng_init(); if (getenv("T_FULL")) { for (int st = 0; st < 6; st++) { E.gen_style = st; E.gen_density = 100; E.gen_accent = 100; for (int t = 0; t < NTRK; t++) E.unit[t] = 1; for (int rep = 0; rep < 3; rep++) { eng_gen_all(); printf("style %d:", st); for (int t = 0; t < NTRK; t++) { int n = 0; for (int k = 0; k < NCELL; k++) if (E.pat[t][k]) n++; printf(" %d", n); } printf("\n"); } } }
  if (getenv("T_GEN")) { for (int t = 0; t < NTRK; t++) { eng_gen_new(t); printf("%-7s", TRK_NAME[t]); for (int k = 0; k < NSTEP; k++) { int v = E.pat[t][k * SUBDIV]; if (t == TK_SUB) printf(v ? "%+3d " : " .  ", eng_sub_semis(v)); else printf("%c ", v ? '0' + v : '.'); } printf("\n"); eng_gen_mutate(t); printf("  mut  "); for (int k = 0; k < NSTEP; k++) { int v = E.pat[t][k * SUBDIV]; if (t == TK_SUB) printf(v ? "%+3d " : " .  ", eng_sub_semis(v)); else printf("%c ", v ? '0' + v : '.'); } printf("\n"); } }
  if (getenv("T_MAX")) { E.gen_density = 100; E.gen_accent = 60; E.gen_style = atoi(getenv("T_MAX")); eng_gen_all(); } if (getenv("T_PG")) { E.gen_poly = 1; for (int r = 0; r < 4; r++) { eng_gen_all(); printf("poly:"); for (int t = 0; t < NTRK; t++) printf(" %s L%d r%d", TRK_NAME[t], E.len[t], E.rate_i[t]); printf("\n"); } } if (getenv("T_ONE")) { int tt = 0, ss = 0; sscanf(getenv("T_ONE"), "%d,%d", &tt, &ss); for (int t = 0; t < NTRK; t++) E.mute[t] = t != tt; E.sel[tt] = ss; for (int k = 0; k < NCELL; k++) E.pat[tt][k] = 0; E.pat[tt][0] = 1; E.sidechain = 0; E.comp = 0; E.cut[tt] = 16000; } if (getenv("T_KICK")) { for (int t = 0; t < NTRK; t++) E.mute[t] = t != 0; E.sel[0] = atoi(getenv("T_KICK")); for (int k = 0; k < NCELL; k++) E.pat[0][k] = 0; E.pat[0][0] = 1; E.sidechain = 0; E.comp = 0; } if (getenv("T_MUTE")) for (int t = 0; t < NTRK; t++) E.mute[t] = 1; if (getenv("T_POLY")) { E.len[1] = 12; E.rate_i[2] = 3; E.len[0] = 14; } int n = (int)(secs * SR); float *buf = malloc((size_t)n * 8); int i = 0; double pk = 0, ss = 0; long bad = 0;
  while (i < n) { double t = (double)i / SR; int c = n - i < 512 ? n - i : 512;
    /* scénario: 0-4 s propre, puis cercles de stick, gel, tape stop, roll */
    float x = 0, y = 0; E.freeze = E.roll = E.tapestop = E.reverse = 0;
    if (t > 4) { float r = fminf(1, (float)(t - 4) / 6.0f), a = (float)(t - 4) * 2.2f; x = sinf(a) * r; y = -cosf(a) * r; }
    if (t > 12) { x = 0.9f; y = 0; } if (t > 14) { x = 0; y = 0.95f; } if (t > 16) { x = -0.6f; y = -0.6f; E.roll = 1; } if (t > 19) { E.roll = 0; x = y = 0; E.freeze = 1; } if (t > 21) { E.freeze = 0; E.tapestop = 1; } if (t > 22.5) E.tapestop = 0;
    if (t > 8 && t < 8.1) { for (int k = 0; k < NTRK; k++) E.sel[k] = (int)(t * 7) % BANK[k].n; }
    { int tt = getenv("T_TRK") ? atoi(getenv("T_TRK")) : 0; E.sx = x; E.sy = y; E.curtrk = tt; for (int q = 0; q < NTRK; q++) { E.tsx[q] = q == tt ? x : 0; E.tsy[q] = q == tt ? y : 0; E.tfreeze[q] = q == tt ? E.freeze : 0; E.troll[q] = q == tt ? E.roll : 0; E.ttape[q] = q == tt ? E.tapestop : 0; E.treverse[q] = q == tt ? E.reverse : 0; } }
    eng_audio(buf + 2 * i, c); i += c; }
  int16_t *o = malloc((size_t)n * 4); for (int k = 0; k < n * 2; k++) { float v = buf[k]; if (v != v) bad++; if (fabsf(v) > pk) pk = fabsf(v); ss += v * v; o[k] = (int16_t)(fmaxf(-1, fminf(1, v)) * 32767); }
  FILE *f = fopen(path, "wb"); if (!f) return 1; uint32_t dl = (uint32_t)n * 4, v32; uint16_t v16; fwrite("RIFF", 1, 4, f); v32 = 36 + dl; fwrite(&v32, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); v32 = 16; fwrite(&v32, 4, 1, f);
  v16 = 1; fwrite(&v16, 2, 1, f); v16 = 2; fwrite(&v16, 2, 1, f); v32 = SR; fwrite(&v32, 4, 1, f); v32 = SR * 4; fwrite(&v32, 4, 1, f); v16 = 4; fwrite(&v16, 2, 1, f); v16 = 16; fwrite(&v16, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&dl, 4, 1, f); fwrite(o, 4, n, f); fclose(f);
  printf("rendu %s: %.0f s, crête %.3f, rms %.3f, NaN %ld\n", path, secs, pk, sqrt(ss / (n * 2.0)), bad); return bad != 0 || pk > 1.0 ? 2 : 0;
}

int main(int argc, char **argv) {
  int scale = 1, full = 0, nosound = 0, buf = 512, nointro = 0; const char *renderp = NULL, *shotp = NULL; double rsecs = 24; char dir[512] = "banks";
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--render") && i + 1 < argc) renderp = argv[++i]; else if (!strcmp(argv[i], "--secs") && i + 1 < argc) rsecs = atof(argv[++i]);
    else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotp = argv[++i]; else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--buf") && i + 1 < argc) buf = atoi(argv[++i]); else if (!strcmp(argv[i], "--banks") && i + 1 < argc) snprintf(dir, sizeof dir, "%s", argv[++i]);
    else if (!strcmp(argv[i], "--nointro")) nointro = 1; else if (!strcmp(argv[i], "--fullscreen")) full = 1; else if (!strcmp(argv[i], "--nosound")) nosound = 1; else if (!strcmp(argv[i], "--noled")) led_off = 1;
  }
  banks_init(dir); eng_init(); if (!renderp && !shotp) settings_load();   /* start of a performance: only KICK and SUB sound, the three others wait muted */ if (!renderp) { E.mute[TK_CLICK] = E.mute[TK_GLITCH] = E.mute[TK_DRUM] = 1; }
  if (renderp) { SDL_Init(0); return render(renderp, rsecs); }
  if (shotp) { float shotg = getenv("SHOTG") ? atof(getenv("SHOTG")) : 0; SDL_Init(0); Gfx g = { calloc(SW * SH, 4) }; E.sx = 0.55f; E.sy = -0.5f; E.destr = 0.55f; E.stut_on = 1; E.slice_beats = 0.0625f; E.semis = 6; E.step = 6; E.freeze = 1;
    for (int i = 0; i < 1024; i++) E.scope[i] = sinf(i * 0.1f) * 0.6f * sinf(i * 0.0065f); for (int k = 0; k < GT_N; k++) ge[k] = shotg; if (getenv("SHOTHELP")) helpOn = 1; if (getenv("SHOTGRID")) { gridShow = 1; E.unit[cur] = 2; } if (getenv("SHOTSET")) { settingsOn = 1; srow = 0; } if (getenv("SHOTRAND")) { randOn = 1; cur = TK_DRUM; rrow = RR_LEN; E.gen_density = 100; for (int q = 0; q < 6; q++) eng_gen_all(); } if (getenv("SHOTVFX")) vfx = atoi(getenv("SHOTVFX")); if (getenv("SHOTFLASH")) flashE = atof(getenv("SHOTFLASH")); if (getenv("SHOTEDIT")) { layer = atoi(getenv("SHOTEDIT")); if (layer == 5) { cur = TK_SUB; E.res[TK_SUB] = 0.6f; } ecur = 6; E.len[1] = 12; E.rate_i[2] = 3; E.pending[0] = 1; pendPreset[0] = 3; } if (getenv("SHOTREC")) { rec.n = 200; for (int i = 0; i < 200; i++) { rec.t[i] = i * 0.02f; rec.x[i] = cosf(i * 0.08f) * 0.8f; rec.y[i] = sinf(i * 0.16f) * 0.6f; } rec.dur = 4; rec.pt = 1.3; rec.state = REC_PLAY; } if (getenv("SHOTINTRO")) { logo_load(); draw_intro(&g, atof(getenv("SHOTINTRO"))); } else if (getenv("SHOTTIME")) { uint64_t t0 = SDL_GetPerformanceCounter(); for (int i = 0; i < 100; i++) { for (int k = 0; k < GT_N; k++) ge[k] = shotg; draw_ui(&g, 1.0 + i * 0.04); } printf("draw %.2f ms\n", (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency() / 100); } if (getenv("SHOTINTRO")) { } else if (getenv("SHOTHIST")) for (int i = 0; i < 24; i++) { if (i >= 14) E.hitflash[i % NTRK]++; for (int q = 0; q < 1024; q++) E.scope[q] = (sinf(q * 0.05f + i * 0.3f) * 0.5f + sinf(q * 0.13f) * 0.2f) * (0.5f + 0.5f * sinf(q * 0.004f + i * 0.4f)); if (getenv("SHOTTRK")) { int tk = atoi(getenv("SHOTTRK")); for (int q = 0; q < 512; q++) E.tscope[tk][q] = sinf(q * 0.12f + i) * 0.6f; E.tsx[tk] = cosf(i * 0.4f) * 0.8f; E.tsy[tk] = sinf(i * 0.4f) * 0.7f; } for (int k = 0; k < GT_N; k++) ge[k] = shotg; draw_ui(&g, 1.0 + i * 0.04); } else draw_ui(&g, 1.0);
    SDL_Surface *s = SDL_CreateRGBSurfaceFrom(g.px, SW, SH, 32, SW * 4, 0xFF0000, 0xFF00, 0xFF, 0xFF000000); SDL_SaveBMP(s, shotp); return 0; }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_Window *win = SDL_CreateWindow("GLITCH-POP", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SW * scale, SH * scale, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL; if (!ren && win) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!win || !ren) { fprintf(stderr, "SDL fenêtre: %s\n", SDL_GetError()); return 1; }
  SDL_RenderSetLogicalSize(ren, SW, SH); SDL_ShowCursor(full ? 0 : 1);
  SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SW, SH); Gfx g = { calloc(SW * SH, 4) }; open_pads();
  SDL_AudioDeviceID adev = 0;
  if (!nosound) { SDL_AudioSpec want = { 0 }, have; want.freq = SR; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = buf; want.callback = audio_cb; adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!adev) fprintf(stderr, "audio indisponible: %s\n", SDL_GetError()); else { if (have.freq != SR || have.format != AUDIO_F32SYS || have.channels != 2) fprintf(stderr, "format audio négocié inattendu: %d Hz\n", have.freq); SDL_PauseAudioDevice(adev, 0); } }
  midi_open(0); logo_load(); double introT0 = -1; int introSkip = nointro; if (!nointro) E.playing = 0;   /* the tune starts when the intro ends */
  uint32_t prev = 0; float kx = 0, ky = 0, pulse = 0; int run = 1; int lastStep = -1; double fq = (double)SDL_GetPerformanceFrequency();
  while (run) {
    double now = SDL_GetPerformanceCounter() / fq; SDL_Event e;
    while (SDL_PollEvent(&e)) { if (e.type == SDL_QUIT) run = 0; else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_JOYDEVICEADDED) open_pads();
      else if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad) { SDL_GameControllerClose(pad); pad = NULL; } }
    uint32_t held = 0; float sx = 0, sy = 0; const Uint8 *k = SDL_GetKeyboardState(NULL);
    float tx = (k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT]), ty = (k[SDL_SCANCODE_DOWN] - k[SDL_SCANCODE_UP]); kx += (tx - kx) * 0.35f; ky += (ty - ky) * 0.35f; sx = kx; sy = ky;
#define KB(sc, bit) if (k[sc]) held |= bit;
    KB(SDL_SCANCODE_Z, B_B) KB(SDL_SCANCODE_X, B_A) KB(SDL_SCANCODE_C, B_X) KB(SDL_SCANCODE_V, B_Y) KB(SDL_SCANCODE_Q, B_L1) KB(SDL_SCANCODE_E, B_R1) KB(SDL_SCANCODE_1, B_L2) KB(SDL_SCANCODE_2, B_R2)
    KB(SDL_SCANCODE_F, B_L3) KB(SDL_SCANCODE_RETURN, B_START) KB(SDL_SCANCODE_RSHIFT, B_SEL) KB(SDL_SCANCODE_TAB, B_MENU) KB(SDL_SCANCODE_W, B_UP) KB(SDL_SCANCODE_S, B_DOWN) KB(SDL_SCANCODE_A, B_LEFT) KB(SDL_SCANCODE_D, B_RIGHT)
    if (pad) { float ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f, ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f; if (hypotf(ax, ay) > hypotf(sx, sy)) { sx = ax; sy = ay; }
#define PB(btn, bit) if (SDL_GameControllerGetButton(pad, btn)) held |= bit;
      /* A/B FIGÉS (validés 2026-12-06): ne pas inverser. Si inversés, vérifier SDL_GAMECONTROLLERCONFIG_FILE au lancement (MANUAL.md). */
      PB(SDL_CONTROLLER_BUTTON_A, B_A) PB(SDL_CONTROLLER_BUTTON_B, B_B) PB(SDL_CONTROLLER_BUTTON_X, B_X) PB(SDL_CONTROLLER_BUTTON_Y, B_Y) PB(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, B_L1) PB(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, B_R1)
      PB(SDL_CONTROLLER_BUTTON_LEFTSTICK, B_L3) PB(SDL_CONTROLLER_BUTTON_BACK, B_SEL) PB(SDL_CONTROLLER_BUTTON_START, B_START) PB(SDL_CONTROLLER_BUTTON_GUIDE, B_MENU) PB(SDL_CONTROLLER_BUTTON_DPAD_UP, B_UP) PB(SDL_CONTROLLER_BUTTON_DPAD_DOWN, B_DOWN) PB(SDL_CONTROLLER_BUTTON_DPAD_LEFT, B_LEFT) PB(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, B_RIGHT)
      if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000) held |= B_L2; if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000) held |= B_R2;
    } else if (joy) { float ax = SDL_JoystickGetAxis(joy, 0) / 32767.0f, ay = SDL_JoystickGetAxis(joy, 1) / 32767.0f; if (hypotf(ax, ay) > hypotf(sx, sy)) { sx = ax; sy = ay; }
      uint8_t hat = SDL_JoystickGetHat(joy, 0); if (hat & SDL_HAT_UP) held |= B_UP; if (hat & SDL_HAT_DOWN) held |= B_DOWN; if (hat & SDL_HAT_LEFT) held |= B_LEFT; if (hat & SDL_HAT_RIGHT) held |= B_RIGHT;
      static const uint32_t JB[11] = { B_B, B_A, B_X, B_Y, B_L1, B_R1, B_SEL, B_START, B_MENU, B_L2, B_R2 }; for (int i = 0; i < 11 && i < SDL_JoystickNumButtons(joy); i++) if (SDL_JoystickGetButton(joy, i)) held |= JB[i]; }
    sx *= 1.06f; sy *= 1.06f; float rr = hypotf(sx, sy); if (rr > 1) { sx /= rr; sy /= rr; }
    { static double ln2; double dtf = ln2 ? now - ln2 : 0.016; ln2 = now; if (dtf > 0.1) dtf = 0.1;   /* stick response: one-pole smoothing, time constant = resp_ms */
      static float lx[NTRK], ly[NTRK], fsx[NTRK], fsy[NTRK]; static int latched[NTRK]; if (holdClear) { holdClear = 0; latched[cur] = 0; lx[cur] = ly[cur] = 0; }
      int l2f = ((held & B_L2) || (held & B_R2)) && !(held & (B_SEL | B_START));   /* R2 (the filter menu) and L2: the stick drives the filter and the main stick control is suspended while held */   /* experimental: with L2 held the stick drives the filter of the current track (cutoff = X, resonance = Y), the stutter stays as it was */
      static int fOn; static float fc0, fr0; fxFiltShow = 0; float rawx = sx, rawy = sy; liveMag = hypotf(rawx, rawy);
      int rh = (held & B_L3) != 0; static int prh; if (rh && !prh) rec_begin(now); if (!rh && prh) rec_end(now); prh = rh;
      float sa = resp_ms < 1 ? 1.0f : 1.0f - expf(-(float)dtf / (resp_ms * 0.001f));
      for (int t = 0; t < NTRK; t++) {   /* every track has its own stick value, latch, smoothing and gesture loop */
        float vx = 0, vy = 0;
        if (t == cur) {
          if (l2f) { float rr_ = hypotf(rawx, rawy);
            if (rr_ >= 0.12f) { if (!fOn) { fOn = 1; fc0 = E.cut[cur]; fr0 = E.res[cur]; } E.cut[cur] = fminf(16000, fmaxf(80, fc0 * powf(2.0f, rawx * 4.0f))); E.res[cur] = fminf(0.9f, fmaxf(0, fr0 - rawy * 0.6f)); fxFiltShow = 1; }
            else if (fOn) { fOn = 0; }   /* release: the filter keeps its value */
            vx = latched[t] ? lx[t] : 0; vy = latched[t] ? ly[t] : 0; }
          else { fOn = 0;
            if (stick_hold && recs[t].state != REC_PLAY) { if (hypotf(rawx, rawy) >= 0.12f) { lx[t] = rawx; ly[t] = rawy; latched[t] = 1; vx = rawx; vy = rawy; } else if (latched[t]) { vx = lx[t]; vy = ly[t]; } }   /* release keeps the value */
            else { latched[t] = 0; lx[t] = ly[t] = 0; vx = rawx; vy = rawy; } }
        } else if (stick_hold && latched[t]) { vx = lx[t]; vy = ly[t]; }   /* a track that is not selected keeps what the stick left on it */
        if (mdx[t] != 0 || mdy[t] != 0) { vx = mdx[t]; vy = mdy[t]; }   /* MIDI stick of this track */
        fsx[t] += (vx - fsx[t]) * sa; fsy[t] += (vy - fsy[t]) * sa; if (vx == 0 && vy == 0 && fabsf(fsx[t]) + fabsf(fsy[t]) < 0.01f) fsx[t] = fsy[t] = 0; vx = fsx[t]; vy = fsy[t];
        { static double lastNow; double dt = lastNow ? now - lastNow : 0.016; if (t == NTRK - 1) lastNow = now; if (t == cur) rec_step(now, dt, &vx, &vy); else rec_play_only(t, dt, &vx, &vy); }
        E.tsx[t] = vx; E.tsy[t] = vy; }
      E.sx = E.tsx[cur]; E.sy = E.tsy[cur]; }
    if ((held & (B_START | B_SEL | B_MENU)) == (B_START | B_SEL | B_MENU)) run = 0;   /* quitter: Start + Select + Menu */
    { static double comboT; static int comboOn, comboFired; int both = (held & B_START) && (held & B_SEL);   /* Start + Select maintenus 0,8 s = quitter; appui bref = mode édition */
      if (both && !comboOn) { comboOn = 1; comboT = now; comboFired = 0; }
      quitProg = 0; if (both && !comboFired) { quitProg = (float)((now - comboT) / 0.8); if (quitProg >= 1) { run = 0; comboFired = 1; } }
      if (comboOn && !both) { comboOn = 0; quitProg = 0; } }
    midi_follow();
    if (introT0 < 0) introT0 = now; int intro = !introSkip && now - introT0 < INTRO_SECS;
    if (intro) { if (held & ~prev) introSkip = 1; prev = held; } else { if (!introSkip || introT0 > 0) { static int started; if (!started) { started = 1; if (!E.playing) { E.playing = 1; eng_resync(); } } } apply_input(held, held & ~prev, now, NULL); prev = held; }
    E.curtrk = cur; for (int t = 0; t < NTRK; t++) { E.tfreeze[t] = t == cur ? E.freeze : 0; E.ttape[t] = t == cur ? E.tapestop : 0; E.troll[t] = t == cur ? E.roll : 0; E.treverse[t] = t == cur ? E.reverse : 0; }   /* the effects act on the selected track only */
    for (int t = 0; t < NTRK; t++) if (!E.pending[t] && pendPreset[t] >= 0) { preset[t] = pendPreset[t]; pendPreset[t] = -1; }
    if (E.step != lastStep) { lastStep = E.step; if (E.step % 4 == 0) pulse = 1; } pulse *= 0.9f;
    led_update(now, pulse);
    { uint64_t d0 = SDL_GetPerformanceCounter(); if (intro && !introSkip) draw_intro(&g, now - introT0); else draw_ui(&g, now); double ms = (SDL_GetPerformanceCounter() - d0) * 1000.0 / fq; static double avg = 8; avg = avg * 0.9 + ms * 0.1; glq = avg > 24 ? 2 : avg > 15 ? 1 : (avg < 11 ? 0 : glq); }
    SDL_UpdateTexture(tex, NULL, g.px, SW * 4); SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
  }
  midi_close(); if (adev) SDL_CloseAudioDevice(adev); led_shutdown(); SDL_Quit(); free(g.px); return 0;
}
