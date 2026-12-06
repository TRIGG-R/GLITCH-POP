/* banques de sons: synthèse intégrée + WAV déposés dans banks/click, banks/tiss, banks/sub */
#include "st.h"
#include <dirent.h>

Bank BANK[NTRK];
const char *TRK_NAME[NTRK] = { "KICK", "CLICK", "GLITCH", "SLICE", "SUB" };

static uint32_t rs = 0x9E3779B9u;
static float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 8388608.0f - 1.0f; }
#define T(i) ((i) / (float)SR)
#define SUBF 43.65f   /* fondamentale des sons SUB (fa 1) */

/* ---- CLICK ---- */
static void kick(float *m, int n, float f0, float f1, float tf, float td, float drive, float click) {
  double ph = 0;
  for (int i = 0; i < n; i++) { float t = T(i), f = f1 + (f0 - f1) * expf(-t / tf); ph += TAU * f / SR;
    float v = sinf((float)ph) * expf(-t / td); if (i < SR / 400) v += click * rnd() * (1 - i / (SR / 400.0f));
    m[i] = tanhf(v * drive) / tanhf(drive); }
}
static void g_kick1(float *m, int n) { kick(m, n, 190, 48, 0.022f, 0.10f, 1.3f, 0.5f); }
static void g_kick2(float *m, int n) { kick(m, n, 130, 42, 0.035f, 0.18f, 1.8f, 0.2f); }
static void g_kick3(float *m, int n) { kick(m, n, 150, 45, 0.03f, 0.16f, 9.0f, 0.4f); }
static void snare(float *m, int n, float f, float dt, float dn, float mix) {
  float lp = 0; double ph = 0;
  for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (f + 60 * expf(-t / 0.01f)) / SR; float nz = rnd(); lp += 0.55f * (nz - lp);
    m[i] = sinf((float)ph) * expf(-t / dt) * (1 - mix) + (nz - lp) * expf(-t / dn) * mix * 1.6f; }
}
static void g_snare1(float *m, int n) { snare(m, n, 190, 0.07f, 0.10f, 0.6f); }
static void g_snare2(float *m, int n) { snare(m, n, 235, 0.07f, 0.06f, 0.38f); }
static void g_rim(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = (sinf(TAU * 1700 * t) * 0.6f + sinf(TAU * 480 * t)) * expf(-t / 0.008f) + (i < 40 ? rnd() * 0.6f : 0); } }
static void g_digi(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = (i < 30 ? 0.9f : 0) + sinf(TAU * 2200 * t) * expf(-t / 0.006f); } }
static void g_tomlow(float *m, int n) { kick(m, n, 170, 62, 0.06f, 0.2f, 1.4f, 0.1f); }
static void g_tom(float *m, int n) { kick(m, n, 260, 90, 0.05f, 0.14f, 1.1f, 0.15f); }


/* ---- mini clics ---- */
static void g_tick(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = (i < 20 ? rnd() : 0) * (1 - i / 20.0f) + sinf(TAU * 3800 * t) * expf(-t / 0.0012f); } }
static void g_wood(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = sinf(TAU * 1250 * t) * expf(-t / 0.0035f) + 0.5f * sinf(TAU * 2750 * t) * expf(-t / 0.002f); } }
static void g_ping(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = sinf(TAU * 5200 * t) * expf(-t / 0.004f) * (i < 6 ? i / 6.0f : 1); } }
static void g_zap(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (900 + 7000 * expf(-t / 0.003f)) / SR; m[i] = sinf((float)ph) * expf(-t / 0.007f); } }
static void g_cnoise(float *m, int n) { float lp = 0; for (int i = 0; i < n; i++) { float x = rnd(); lp += 0.7f * (x - lp); m[i] = (x - lp) * (i < 90 ? 1 - i / 90.0f : 0); } }
static void g_pop(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (500 + 900 * expf(-t / 0.002f)) / SR; m[i] = sinf((float)ph) * expf(-t / 0.005f); } }
static void g_glitch(float *m, int n) { float h = 0; for (int i = 0; i < n; i++) { if (i % 9 == 0) h = rnd(); m[i] = h * (i < 160 ? 1 - i / 160.0f : 0) * (((i / 23) & 1) ? 1 : 0.4f); } }
static void crush(float *m, int n, int hold, float bits) { float lv = exp2f(bits - 1), h = 0; for (int i = 0; i < n; i++) { if (i % hold == 0) h = floorf(m[i] * lv + 0.5f) / lv; m[i] = h; } }
static void g_tickc(float *m, int n) { g_tick(m, n); crush(m, n, 3, 4); }
static void g_zapc(float *m, int n) { g_zap(m, n); crush(m, n, 4, 5); }
static void g_noisec(float *m, int n) { g_cnoise(m, n); crush(m, n, 2, 3); }
static void g_hardcore(float *m, int n) { kick(m, n, 320, 44, 0.040f, 0.30f, 18.0f, 0.3f); for (int i = 0; i < n; i++) m[i] = tanhf(m[i] * 2.5f); }
static void g_gabber(float *m, int n) { kick(m, n, 400, 38, 0.060f, 0.42f, 30.0f, 0.5f); for (int i = 0; i < n; i++) m[i] = fmaxf(-0.8f, fminf(0.8f, m[i] * 3.0f)); }

/* ---- GLITCH: mini glitches numériques, 5 à 70 ms ---- */
static void g_gbit(float *m, int n) { float h = 0; for (int i = 0; i < n; i++) { if (i % 11 == 0) h = floorf(rnd() * 4) / 4; m[i] = h * expf(-T(i) / 0.02f) * (((i / 330) & 1) ? 0.5f : 1); } }
static void g_gzip(float *m, int n) { double ph = 0; float h = 0; for (int i = 0; i < n; i++) { float t = T(i), u = t / 0.03f; ph += TAU * (400 + 9000 * u * u) / SR; if (i % 5 == 0) h = sinf((float)ph) > 0 ? 1.0f : -1.0f; m[i] = h * fmaxf(0, 1 - u); } }
static void g_gcrackle(float *m, int n) { float v = 0; for (int i = 0; i < n; i++) { v = v * 0.55f + (rnd() > 0.965f ? rnd() * 1.6f : 0); m[i] = v * expf(-T(i) / 0.03f); } }
static void g_gdata(float *m, int n) { float h = 0; int step = 24; for (int i = 0; i < n; i++) { if (i % 480 == 0) step = 8 + (int)((rnd() * 0.5f + 0.5f) * 40); if (i % step == 0) h = floorf(rnd() * 2) / 1.0f * (rnd() > 0 ? 1 : -1); m[i] = h * (i < n - 100 ? 1 : 0); } }
static void g_gbuzz(float *m, int n) { float ph = 0; for (int i = 0; i < n; i++) { ph += 1100.0f / SR; if (ph > 1) ph -= 1; int pulse = (i / 260) % 2 == 0 && i < 260 * 5; m[i] = pulse ? (ph * 2 - 1) : 0; } }
static void g_gstut(float *m, int n) { float seg[170], lp = 0; for (int k = 0; k < 170; k++) { lp += 0.35f * (rnd() - lp); seg[k] = lp * 2.2f; } for (int i = 0; i < n; i++) m[i] = seg[i % 170] * powf(0.86f, (float)(i / 170)); }
static void g_gdrop(float *m, int n) { double ph = 0; float h = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (200 + 2800 * expf(-t / 0.012f)) / SR; if (i % 3 == 0) h = sinf((float)ph) > 0 ? 1.0f : -1.0f; m[i] = h * expf(-t / 0.02f); } }
static void g_gticks(float *m, int n) { memset(m, 0, n * sizeof(float)); float tk = 0.002f, gap = 0.012f; for (int k = 0; k < 7; k++) { int s0 = (int)(tk * SR); for (int j = 0; j < 90 && s0 + j < n; j++) m[s0 + j] += sinf(TAU * 4200 * T(j)) * expf(-T(j) / 0.0007f) + (j < 6 ? rnd() * 0.5f : 0); tk += gap; gap *= 0.72f; } }

/* ---- SUB (note de base SUBF) ---- */
static void g_sub1(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * SUBF / SR; m[i] = sinf((float)ph) * fminf(1, t / 0.004f) * expf(-t / 0.55f); } }
static void g_sub2(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (SUBF + 60 * expf(-t / 0.03f)) / SR; m[i] = tanhf(sinf((float)ph) * 1.6f) * fminf(1, t / 0.003f) * expf(-t / 0.7f); } }
static void g_sub3(float *m, int n) { float a = 0, b = 0, lp = 0; double ph = 0;
  for (int i = 0; i < n; i++) { float t = T(i); a += 2 * SUBF * 2 * 1.007f / SR; if (a > 1) a -= 2; b += 2 * SUBF * 2 * 0.993f / SR; if (b > 1) b -= 2; lp += 0.035f * ((a + b) * 0.5f - lp); ph += TAU * SUBF / SR;
    m[i] = (lp * 3.0f + sinf((float)ph) * 0.7f) * fminf(1, t / 0.006f) * expf(-t / 0.55f); } }
static void g_sub4(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * SUBF / SR; m[i] = sinf(sinf((float)ph) * (2.5f + 3 * expf(-t / 0.1f))) * fminf(1, t / 0.004f) * expf(-t / 0.55f); } }
static void g_sub5(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * SUBF / SR; float l = 0.55f + 0.45f * sinf(TAU * 7.0f * t); m[i] = (sinf((float)ph) + 0.4f * sinf(2 * (float)ph) * l) * l * expf(-t / 0.6f); } }
static void g_sub6(float *m, int n) { float lp = 0, lp2 = 0; double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += SUBF / SR; float sq = fmodf((float)ph, 1.0f) < 0.5f ? 1 : -1; lp += 0.02f * (sq - lp); lp2 += 0.1f * (lp - lp2); m[i] = lp2 * 4 * fminf(1, t / 0.005f) * expf(-t / 0.55f); } }
static void g_sub7(float *m, int n) { double ph = 0, pm = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * SUBF / SR; pm += TAU * SUBF * 2 / SR; m[i] = sinf((float)ph + (1.5f + 4 * expf(-t / 0.15f)) * sinf((float)pm)) * fminf(1, t / 0.004f) * expf(-t / 0.55f); } }
static void g_sub8(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (SUBF * (0.7f + 2.3f * expf(-t / 0.2f))) / SR; m[i] = sinf((float)ph) * fminf(1, t / 0.003f) * expf(-t / 0.6f); } }

/* ---- KICK / TRASH hardcore ---- */
static void g_kdoom(float *m, int n) { kick(m, n, 210, 33, 0.09f, 0.55f, 26.0f, 0.3f); for (int i = 0; i < n; i++) m[i] = tanhf(m[i] * 3.0f); }
static void g_kcrush(float *m, int n) { g_hardcore(m, n); crush(m, n, 3, 5); }
static void g_tsnare(float *m, int n) { snare(m, n, 210, 0.09f, 0.10f, 0.42f); for (int i = 0; i < n; i++) m[i] = fmaxf(-0.7f, fminf(0.7f, m[i] * 3.5f)); crush(m, n, 2, 5); }
static void g_tcrash(float *m, int n) { double ph[5] = { 0 }; static const float F[5] = { 1180, 1730, 2310, 3070, 4210 }; float lp = 0;
  for (int i = 0; i < n; i++) { float t = T(i), sq = 0; for (int k = 0; k < 5; k++) { ph[k] += F[k] / SR; sq += fmodf((float)ph[k], 1.0f) < 0.5f ? 1.0f : -1.0f; } lp += 0.4f * (rnd() - lp);
    m[i] = fmaxf(-0.8f, fminf(0.8f, (sq * 0.25f + (rnd() - lp) * 1.2f) * expf(-t / 0.12f) * 2.5f)); } crush(m, n, 2, 4); }
/* ---- more kicks: trance, house, Berlin techno ---- */
static void g_ktrance(float *m, int n) { kick(m, n, 175, 50, 0.028f, 0.30f, 2.8f, 0.35f); for (int i = 0; i < n; i++) m[i] = tanhf(m[i] * 1.4f); }   /* punchy click on top, long tonal body */
static void g_khouse(float *m, int n) { kick(m, n, 190, 54, 0.020f, 0.20f, 1.7f, 0.30f); }                                                          /* round 909-style thump */
static void g_kberlin(float *m, int n) { kick(m, n, 135, 43, 0.045f, 0.38f, 13.0f, 0.2f); double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * 44.0f / SR; m[i] = tanhf(m[i] * 2.0f + 0.5f * sinf((float)ph) * expf(-t / 0.5f) * fminf(1, t / 0.02f)); } }   /* hard, distorted, with a rumble tail */
static void g_krumble(float *m, int n) { kick(m, n, 120, 40, 0.06f, 0.45f, 9.0f, 0.1f); float lp = 0, lp2 = 0; for (int i = 0; i < n; i++) { float t = T(i); lp += 0.03f * (tanhf(m[i] * 3.0f) - lp); lp2 += 0.2f * (lp - lp2); m[i] = lp2 * 3.0f + 0.0f * t; } }   /* dark, filtered rumble */
/* ---- SLICE: synth stabs, voice chops and guitar, all synthesized (no samples needed) ---- */
static float wrap1(double x) { return (float)(x - floor(x)); }
static void stab(float *m, int n, const float *ratio, int nc, float base, float det, float fc0, float fc1, float tfc, float decay) {   /* detuned saw chord through a closing low-pass */
  double ph[6][3]; memset(ph, 0, sizeof ph); float lp = 0, lp2 = 0;
  for (int i = 0; i < n; i++) { float t = T(i), s = 0;
    for (int c = 0; c < nc; c++) for (int d = 0; d < 3; d++) { ph[c][d] += base * ratio[c] * (1 + (d - 1) * det) / SR; s += (wrap1(ph[c][d]) * 2 - 1) * (0.5f / nc); }
    float fc = fc0 + (fc1 - fc0) * expf(-t / tfc), a = 1 - expf(-TAU * fc / SR); lp += a * (s - lp); lp2 += a * (lp - lp2); m[i] = lp2 * expf(-t / decay) * fminf(1, t / 0.003f); }
}
static void g_stabminor(float *m, int n) { static const float ch[4] = { 1.0f, 1.189f, 1.498f, 1.782f }; stab(m, n, ch, 4, 262, 0.006f, 500, 5500, 0.10f, 0.22f); }                 /* minor 7th stab */
static void g_stabrave(float *m, int n) { static const float ch[5] = { 1.0f, 1.0f, 1.498f, 2.0f, 2.0f }; double ph[5][3]; memset(ph, 0, sizeof ph); float lp = 0, lp2 = 0;   /* hoover-ish: pitch drop and a wobbling filter */
  for (int i = 0; i < n; i++) { float t = T(i), s = 0, bend = 1 + 0.35f * expf(-t / 0.06f);
    for (int c = 0; c < 5; c++) for (int d = 0; d < 3; d++) { ph[c][d] += 262 * ch[c] * bend * (1 + (d - 1) * (0.012f + 0.01f * c)) / SR; s += (wrap1(ph[c][d]) * 2 - 1) * 0.1f; }
    float fc = 900 + 2600 * (0.5f + 0.5f * sinf(TAU * 9 * t)) * expf(-t / 0.25f) + 1500 * expf(-t / 0.05f), a = 1 - expf(-TAU * fc / SR); lp += a * (s - lp); lp2 += a * (lp - lp2); m[i] = tanhf(lp2 * 2.2f) * expf(-t / 0.28f) * fminf(1, t / 0.004f); } }
static void g_stabhouse(float *m, int n) { static const float ch[4] = { 1.0f, 1.26f, 1.498f, 1.888f }; memset(m, 0, n * sizeof(float));   /* organ-ish major 7th stab */
  for (int c = 0; c < 4; c++) for (int i = 0; i < n; i++) { float t = T(i), f = 330 * ch[c]; m[i] += (sinf(TAU * f * t) + 0.5f * sinf(TAU * 2 * f * t) + 0.25f * sinf(TAU * 3 * f * t)) * 0.12f * expf(-t / 0.12f) * fminf(1, t / 0.002f); } }
/* ---- lo-fi techno material: dub chords, tape keys, acid, bleeps, metal, industrial hits; every sound goes through a lo-fi pass
 *      (sample-rate reduction + bit crush + dull low-pass) ---- */
static void echo_fx(float *m, int n, float delay, float fb, int taps) { int d = (int)(delay * SR);
  float *c = malloc(n * sizeof(float)); memcpy(c, m, n * sizeof(float)); for (int k = 1; k <= taps; k++) { float g = powf(fb, (float)k); for (int i = k * d; i < n; i++) m[i] += c[i - k * d] * g; } free(c); }
static void lofi_pass(float *m, int n, int hold, int bits, float fc) { float pk = 1e-6f; for (int i = 0; i < n; i++) if (fabsf(m[i]) > pk) pk = fabsf(m[i]); float lv = exp2f(bits - 1), h = 0, lp = 0, a = 1 - expf(-TAU * fc / SR);
  for (int i = 0; i < n; i++) { if (i % hold == 0) h = floorf(m[i] / pk * lv + 0.5f) / lv; lp += a * (h - lp); m[i] = lp; } }
static void g_dubchord(float *m, int n) { static const float ch[4] = { 1.0f, 1.189f, 1.498f, 1.782f }; stab(m, n, ch, 4, 196, 0.008f, 260, 1500, 0.12f, 0.20f); echo_fx(m, n, 0.19f, 0.55f, 3); }
static void g_dubecho(float *m, int n) { static const float ch[2] = { 1.0f, 1.5f }; stab(m, n, ch, 2, 196, 0.01f, 300, 1800, 0.08f, 0.10f); echo_fx(m, n, 0.14f, 0.6f, 4); }
static void fmkey(float *m, int n, float f, float gain, float decay) { for (int i = 0; i < n; i++) { float t = T(i), idx = 0.4f + 2.0f * expf(-t / 0.05f); m[i] += gain * (sinf(TAU * f * t + idx * sinf(TAU * f * t)) + 0.25f * sinf(TAU * 4 * f * t) * expf(-t / 0.03f)) * expf(-t / decay) * fminf(1, t / 0.002f); } }
static void g_lofikeys(float *m, int n) { memset(m, 0, n * sizeof(float)); fmkey(m, n, 262, 1.0f, 0.35f); }
static void g_rhodes(float *m, int n) { memset(m, 0, n * sizeof(float)); fmkey(m, n, 262, 0.6f, 0.4f); fmkey(m, n, 311, 0.6f, 0.4f); fmkey(m, n, 392, 0.6f, 0.4f); }
static void acid(float *m, int n, float f, float fc0, float fc1, float tfc, float decay, float q, float drive) { double ph = 0; float lo = 0, bp = 0;
  for (int i = 0; i < n; i++) { float t = T(i); ph += f / SR; float src = wrap1(ph) * 2 - 1, fc = fc1 + (fc0 - fc1) * expf(-t / tfc), ff = 2 * sinf(3.14159265f * fminf(fc, 6000) / SR);
    lo += ff * bp; float hp = src - lo - q * bp; bp += ff * hp; m[i] = tanhf(lo * drive) * expf(-t / decay) * fminf(1, t / 0.002f); } }
static void g_acidblip(float *m, int n) { acid(m, n, 131, 2600, 250, 0.07f, 0.16f, 0.18f, 1.6f); }
static void g_acidstab(float *m, int n) { acid(m, n, 175, 3200, 400, 0.14f, 0.30f, 0.14f, 2.4f); }
static void g_bleepup(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (300 + 650 * (1 - expf(-t / 0.03f))) / SR; m[i] = sinf((float)ph) * expf(-t / 0.07f); } }
static void g_bleepdown(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (200 + 1000 * expf(-t / 0.04f)) / SR; m[i] = (sinf((float)ph) + 0.3f * sinf(2 * (float)ph)) * expf(-t / 0.10f); } }
static void g_basspluck(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (98 * (1 + 0.5f * expf(-t / 0.02f))) / SR; m[i] = tanhf(sinf((float)ph) * 2.2f) * expf(-t / 0.2f); } }
static void g_clave(float *m, int n) { for (int i = 0; i < n; i++) { float t = T(i); m[i] = (sinf(TAU * 1180 * t) + 0.5f * sinf(TAU * 1760 * t)) * expf(-t / 0.025f); } }
static void g_tomlofi(float *m, int n) { kick(m, n, 230, 95, 0.04f, 0.18f, 1.4f, 0.1f); }
static void g_metalping(float *m, int n) { static const float R[5] = { 1.0f, 2.76f, 5.40f, 8.93f, 13.3f }; memset(m, 0, n * sizeof(float)); for (int k = 0; k < 5; k++) for (int i = 0; i < n; i++) { float t = T(i); m[i] += sinf(TAU * 330 * R[k] * t) * expf(-t / (0.25f / (1 + k * 0.7f))) / (1 + k * 0.5f); } }
static void g_indhit(float *m, int n) { float lp = 0; for (int i = 0; i < n; i++) { float t = T(i); lp += 0.12f * (rnd() - lp); m[i] = sinf(TAU * (70 + 90 * expf(-t / 0.02f)) * t) * expf(-t / 0.12f) + 0.8f * lp * expf(-t / 0.03f) + 0.3f * sinf(TAU * 410 * t) * sinf(TAU * 137 * t) * expf(-t / 0.08f); } }
static void g_strstab(float *m, int n) { static const float ch[3] = { 1.0f, 1.26f, 1.498f }; stab(m, n, ch, 3, 262, 0.01f, 700, 1600, 0.2f, 0.35f); for (int i = 0; i < n; i++) m[i] *= fminf(1, (float)i / (0.02f * SR)); }
static void g_organchord(float *m, int n) { g_stabhouse(m, n); }
static void g_padswell(float *m, int n) { static const float ch[3] = { 1.0f, 1.189f, 1.498f }; stab(m, n, ch, 3, 196, 0.012f, 400, 400, 1.0f, 10.0f); for (int i = 0; i < n; i++) { float u = (float)i / n; m[i] *= powf(u, 1.5f) * fminf(1, (n - i) / (0.05f * SR)); } }
static void g_arpblip(float *m, int n) { static const float nt[4] = { 262, 330, 392, 523 }; memset(m, 0, n * sizeof(float)); int sl = (int)(0.045f * SR); for (int k = 0; k < 4; k++) for (int j = 0; j < sl && k * sl + j < n; j++) { float t = T(j); m[k * sl + j] = (sinf(TAU * nt[k] * t) > 0 ? 0.6f : -0.6f) * expf(-t / 0.03f); } }
static void g_zaplofi(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (150 + 2250 * expf(-t / 0.03f)) / SR; m[i] = sinf((float)ph) * expf(-t / 0.08f); } }
static void g_vinylpop(float *m, int n) { memset(m, 0, n * sizeof(float)); float lp = 0; for (int i = 0; i < n; i++) { float t = T(i); lp += 0.25f * ((rnd() > 0.992f ? rnd() * 2.0f : 0) - lp); m[i] = lp * expf(-t / 0.12f) + 0.9f * sinf(TAU * 62 * t) * expf(-t / 0.05f); } }
static void g_dubsiren(float *m, int n) { double ph = 0; for (int i = 0; i < n; i++) { float t = T(i); ph += TAU * (550 + 250 * sinf(TAU * 3.2f * t)) / SR; m[i] = sinf((float)ph) * expf(-t / 0.15f) * fminf(1, t / 0.005f); } echo_fx(m, n, 0.17f, 0.55f, 3); }
typedef void (*GenFn)(float *, int);
static int lf_hold, lf_bits; static float lf_fc;   /* lo-fi pass for the next sound (set by add_lofi) */
static void add_gen(int trk, const char *name, float secs, GenFn fn) {
  Bank *b = &BANK[trk]; if (b->n >= MAXSND) return;
  int n = (int)(secs * SR); float *m = malloc(n * sizeof(float)), pk = 1e-6f; fn(m, n); if (lf_hold) lofi_pass(m, n, lf_hold, lf_bits, lf_fc);
  for (int i = 0; i < n; i++) if (fabsf(m[i]) > pk) pk = fabsf(m[i]);
  if (trk == TK_SUB) { for (int i = 0; i < n; i++) m[i] = tanhf(m[i] / pk * 2.6f); pk = 1; for (int i = 0; i < n; i++) if (fabsf(m[i]) > pk) pk = fabsf(m[i]); }
  float *d = malloc(n * 2 * sizeof(float)), k = 0.9f / pk;
  for (int i = 0; i < n; i++) { float f = i > n - 200 ? (n - i) / 200.0f : 1; d[2 * i] = d[2 * i + 1] = m[i] * k * f; }
  free(m); Snd *s = &b->s[b->n++]; snprintf(s->name, sizeof s->name, "%s", name); s->d = d; s->n = n; s->rate = trk == TK_CLICK ? 0.55f : trk == TK_GLITCH ? 0.96f : 1.0f;   /* clics et glitches: une octave plus bas */
}

static void add_wavs(int trk, const char *dir) {
  DIR *dp = opendir(dir); if (!dp) return; struct dirent *e;
  while ((e = readdir(dp))) {
    size_t L = strlen(e->d_name); if (L < 5 || strcasecmp(e->d_name + L - 4, ".wav") || BANK[trk].n >= MAXSND) continue;
    char path[512]; snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    SDL_AudioSpec sp; Uint8 *buf; Uint32 len; if (!SDL_LoadWAV(path, &sp, &buf, &len)) { fprintf(stderr, "wav illisible: %s\n", path); continue; }
    SDL_AudioCVT cvt; if (SDL_BuildAudioCVT(&cvt, sp.format, sp.channels, sp.freq, AUDIO_F32SYS, 2, SR) < 0) { SDL_FreeWAV(buf); continue; }
    cvt.len = (int)len; cvt.buf = malloc((size_t)len * (cvt.len_mult > 0 ? cvt.len_mult : 1)); memcpy(cvt.buf, buf, len); SDL_FreeWAV(buf);
    if (SDL_ConvertAudio(&cvt)) { free(cvt.buf); continue; }
    int n = cvt.len_cvt / 8; if (n > SR * 4) n = SR * 4; if (n < 16) { free(cvt.buf); continue; }
    float pk = 1e-6f; float *d = (float *)cvt.buf; for (int i = 0; i < n * 2; i++) if (fabsf(d[i]) > pk) pk = fabsf(d[i]);
    float k = 0.9f / pk; for (int i = 0; i < n * 2; i++) d[i] *= k;
    Snd *s = &BANK[trk].s[BANK[trk].n++]; snprintf(s->name, sizeof s->name, "%.14s", e->d_name);
    char *dot = strrchr(s->name, '.'); if (dot) *dot = 0; for (char *c = s->name; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    s->d = d; s->n = n; s->rate = 1;
  }
  closedir(dp);
}

void banks_init(const char *dir) {
  memset(BANK, 0, sizeof BANK);
  /* 5 pistes x 5 sons: kicks hardcore, mini clics tonals, mini glitches, batterie (snare / toms / rim), gros SUB. Peu de bruit. */
  add_gen(0, "KICK HARDCORE", 0.55f, g_hardcore); add_gen(0, "KICK GABBER", 0.70f, g_gabber); add_gen(0, "KICK DOOM", 0.90f, g_kdoom);
  add_gen(0, "KICK CRUSH", 0.55f, g_kcrush); add_gen(0, "KICK PUNCH", 0.25f, g_kick3);
  add_gen(0, "KICK TRANCE", 0.60f, g_ktrance); add_gen(0, "KICK HOUSE", 0.40f, g_khouse); add_gen(0, "KICK BERLIN", 0.80f, g_kberlin); add_gen(0, "KICK RUMBLE", 1.00f, g_krumble);
  add_gen(1, "CLIC TICK", 0.02f, g_tickc); add_gen(1, "CLIC ZAP", 0.04f, g_zapc); add_gen(1, "CLIC WOOD", 0.03f, g_wood);
  add_gen(1, "CLIC PING", 0.03f, g_ping); add_gen(1, "CLIC POP", 0.03f, g_pop);
  add_gen(2, "ZIP", 0.04f, g_gzip); add_gen(2, "DROP", 0.06f, g_gdrop); add_gen(2, "BUZZ", 0.07f, g_gbuzz);
  add_gen(2, "TICK RUSH", 0.08f, g_gticks); add_gen(2, "MICRO LOOP", 0.04f, g_gstut);
  add_gen(3, "STAB MINOR", 0.45f, g_stabminor); add_gen(3, "STAB RAVE", 0.50f, g_stabrave);
  /* SLICE: 20 lo-fi techno sounds (sample-rate reduction, bit crush, dull filter) */
#define LOFI(h, b, f, name, secs, fn) lf_hold = h; lf_bits = b; lf_fc = f; add_gen(3, name, secs, fn);
  LOFI(3, 9, 3200, "DUB CHORD", 1.0f, g_dubchord) LOFI(3, 9, 3000, "DUB ECHO", 0.9f, g_dubecho) LOFI(2, 9, 4200, "LOFI KEYS", 0.5f, g_lofikeys) LOFI(2, 8, 3800, "RHODES CHORD", 0.55f, g_rhodes)
  LOFI(2, 9, 4500, "ACID BLIP", 0.25f, g_acidblip) LOFI(2, 8, 4500, "ACID STAB", 0.4f, g_acidstab) LOFI(3, 8, 4000, "BLEEP UP", 0.14f, g_bleepup) LOFI(3, 8, 4000, "BLEEP DOWN", 0.18f, g_bleepdown)
  LOFI(2, 9, 2400, "BASS PLUCK", 0.3f, g_basspluck) LOFI(3, 7, 4200, "CLAVE", 0.10f, g_clave) LOFI(3, 8, 3000, "TOM LOFI", 0.3f, g_tomlofi) LOFI(3, 8, 4500, "METAL PING", 0.45f, g_metalping)
  LOFI(4, 7, 3200, "INDUSTRIAL HIT", 0.35f, g_indhit) LOFI(3, 9, 3000, "STRING STAB", 0.5f, g_strstab) LOFI(3, 8, 3600, "ORGAN CHORD", 0.30f, g_organchord) LOFI(3, 9, 2800, "PAD SWELL", 0.6f, g_padswell)
  LOFI(3, 7, 4500, "ARP BLIP", 0.20f, g_arpblip) LOFI(3, 8, 4200, "ZAP LOFI", 0.16f, g_zaplofi) LOFI(4, 8, 3500, "VINYL POP", 0.30f, g_vinylpop) LOFI(3, 9, 3200, "DUB SIREN", 0.9f, g_dubsiren)
  lf_hold = 0;
  add_gen(4, "SUB SINE", 1.00f, g_sub1); add_gen(4, "SUB 808", 1.10f, g_sub2); add_gen(4, "SUB REESE", 1.10f, g_sub3);
  add_gen(4, "SUB FOLD", 1.10f, g_sub4); add_gen(4, "SUB GROWL", 1.10f, g_sub7);
  const char *sub[NTRK] = { "kick", "click", "glitch", "slice", "sub" };
  for (int t = 0; t < NTRK; t++) { char p[600]; snprintf(p, sizeof p, "%s/%s", dir, sub[t]); add_wavs(t, p); }
}
