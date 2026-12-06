/* rendu logiciel ARGB8888 640x480 — fonctionne sur tout backend SDL (KMS/DRM, fbdev, bureau) */
#include "st.h"
#include "font3.h"   /* DIN Condensed Bold, proportional, upper case */

static inline float clampf_(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

uint32_t rgba(int r, int g, int b, int a) { return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b; }

/* high-contrast minimalist palette: colours are reduced to white / grey, and only the "hot" hues (reds) keep the signal-red accent */
uint32_t hsl(float h, float s, float l, float a) {
  h = fmodf(h, 360.0f); if (h < 0) h += 360.0f; float b = clampf_(l * 1.65f, 0, 1); int al = (int)(clampf_(a, 0, 1) * 255);
  if (s > 0.5f && (h < 28 || h > 340)) return rgba((int)(255 * b), (int)(45 * b), 0, al);
  return rgba((int)(255 * b), (int)(255 * b), (int)(255 * b), al);
}

void g_blendpx(Gfx *g, int x, int y, uint32_t c, float k) {
  if ((unsigned)x >= SW || (unsigned)y >= SH) return;
  float a = ((c >> 24) & 255) / 255.0f * k; if (a <= 0) return;
  uint32_t *d = &g->px[y * SW + x], D = *d;
  int dr = (D >> 16) & 255, dg = (D >> 8) & 255, db = D & 255, sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
  dr += (int)((sr - dr) * a); dg += (int)((sg - dg) * a); db += (int)((sb - db) * a);
  *d = 0xFF000000u | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

uint32_t g_over(uint32_t D, uint32_t c) {
  float a = ((c >> 24) & 255) / 255.0f; int dr = (D >> 16) & 255, dg = (D >> 8) & 255, db = D & 255, sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
  dr += (int)((sr - dr) * a); dg += (int)((sg - dg) * a); db += (int)((sb - db) * a); return 0xFF000000u | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

void g_clear(Gfx *g, uint32_t c) { for (int i = 0; i < SW * SH; i++) g->px[i] = c; }

void g_rect(Gfx *g, int x, int y, int w, int h, uint32_t c) {
  for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) g_blendpx(g, i, j, c, 1);
}
void g_frame(Gfx *g, int x, int y, int w, int h, int th, uint32_t c) {
  g_rect(g, x, y, w, th, c); g_rect(g, x, y + h - th, w, th, c); g_rect(g, x, y, th, h, c); g_rect(g, x + w - th, y, th, h, c);
}

void g_line(Gfx *g, float x0, float y0, float x1, float y1, float w, uint32_t c) {
  float r = w * 0.5f;
  int minx = (int)floorf(fminf(x0, x1) - r - 1), maxx = (int)ceilf(fmaxf(x0, x1) + r + 1);
  int miny = (int)floorf(fminf(y0, y1) - r - 1), maxy = (int)ceilf(fmaxf(y0, y1) + r + 1);
  if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx >= SW) maxx = SW - 1; if (maxy >= SH) maxy = SH - 1;
  float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
  for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
    float px = x + 0.5f, py = y + 0.5f, t = l2 > 0 ? clampf_(((px - x0) * dx + (py - y0) * dy) / l2, 0, 1) : 0;
    float ex = x0 + t * dx - px, ey = y0 + t * dy - py, d = sqrtf(ex * ex + ey * ey), cov = clampf_(r + 0.5f - d, 0, 1);
    if (cov > 0) g_blendpx(g, x, y, c, cov);
  }
}

void g_disc(Gfx *g, float cx, float cy, float r, uint32_t c) {
  int minx = (int)floorf(cx - r - 1), maxx = (int)ceilf(cx + r + 1), miny = (int)floorf(cy - r - 1), maxy = (int)ceilf(cy + r + 1);
  for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
    float dx = x + 0.5f - cx, dy = y + 0.5f - cy, cov = clampf_(r + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
    if (cov > 0) g_blendpx(g, x, y, c, cov);
  }
}

void g_arc(Gfx *g, float cx, float cy, float r, float a0, float a1, float w, uint32_t c) {
  float ro = r + w * 0.5f, ri = r - w * 0.5f, span = a1 - a0;
  int minx = (int)floorf(cx - ro - 1), maxx = (int)ceilf(cx + ro + 1), miny = (int)floorf(cy - ro - 1), maxy = (int)ceilf(cy + ro + 1);
  for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
    float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
    float cov = clampf_(fminf(ro + 0.5f - d, d - ri + 0.5f), 0, 1); if (cov <= 0) continue;
    if (span < TAU - 0.001f) { float a = atan2f(dy, dx) - a0; a = fmodf(a, TAU); if (a < 0) a += TAU; if (a > span) continue; }
    g_blendpx(g, x, y, c, cov);
  }
}
void g_circle(Gfx *g, float cx, float cy, float r, float w, uint32_t c) { g_arc(g, cx, cy, r, 0, TAU, w, c); }

/* halo additif: dégradé radial */
void g_glow(Gfx *g, float cx, float cy, float r, uint32_t c) {
  float ca = ((c >> 24) & 255) / 255.0f; int sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
  int minx = (int)(cx - r), maxx = (int)(cx + r) + 1, miny = (int)(cy - r), maxy = (int)(cy + r) + 1;
  if (minx < 0) minx = 0; if (miny < 0) miny = 0; if (maxx >= SW) maxx = SW - 1; if (maxy >= SH) maxy = SH - 1;
  for (int y = miny; y <= maxy; y++) for (int x = minx; x <= maxx; x++) {
    float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy) / r; if (d >= 1) continue;
    float k = (1 - d) * (1 - d) * ca; uint32_t *p = &g->px[y * SW + x], D = *p;
    int dr = (D >> 16) & 255, dg = (D >> 8) & 255, db = D & 255;
    dr += (int)(sr * k); dg += (int)(sg * k); db += (int)(sb * k); if (dr > 255) dr = 255; if (dg > 255) dg = 255; if (db > 255) db = 255;
    *p = 0xFF000000u | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
  }
}

/* texte: décode UTF-8 vers Latin-1, quelques symboles remplacés */
static int next_cp(const char **s) {
  const unsigned char *p = (const unsigned char *)*s; int cp = *p;
  if (cp < 0x80) { (*s)++; return cp; }
  if ((cp & 0xE0) == 0xC0 && p[1]) { cp = ((cp & 0x1F) << 6) | (p[1] & 0x3F); *s += 2; return cp; }
  if ((cp & 0xF0) == 0xE0 && p[1] && p[2]) { cp = ((cp & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); *s += 3; }
  else (*s)++;
  switch (cp) { case 0x2192: return '>'; case 0x2190: return '<'; case 0x2191: return '^'; case 0x2193: return 'v'; case 0x25CF: return '*'; case 0x266F: return '#'; case 0x2605: return '*'; case 0x2212: return '-'; }
  return '?';
}
static float tfx; static uint32_t tfs = 0x2545F491u;
static float tfr(void) { tfs ^= tfs << 13; tfs ^= tfs >> 17; tfs ^= tfs << 5; return (tfs & 0xFFFF) / 65536.0f; }
void g_textfx(float a) { tfx = a; }
/* un glyphe 1 bit, avec séparation RVB et tremblement par lignes (texte de télé abîmée) */
static void glyph_fx(Gfx *g, int x, int y, int cw, int ch, const unsigned short *rows16, const unsigned char *rows8, int scale, uint32_t c) {
  int split = tfx > 0.05f ? 1 + (int)(tfx * 2.5f) : 0; int hit = tfx > 0.05f && tfr() < tfx * 0.12f; int dxj = hit ? (int)((tfr() - 0.5f) * 10 * tfx) : 0;
  static const uint32_t PAS[3] = { 0xFFFF2040u, 0xFF20FF60u, 0 };
  for (int pass = split ? 0 : 2; pass < 3; pass++) {
    uint32_t col = pass == 2 ? c : PAS[pass]; int ox = pass == 0 ? -split : pass == 1 ? split : 0; int al = pass == 2 ? 255 : 150;
    for (int r = 0; r < ch; r++) { unsigned b = rows16 ? rows16[r] : (unsigned)rows8[r] << 8; if (!b) continue;
      int jx = (split && (r & 3) == 0 && tfr() < tfx * 0.25f) ? (int)((tfr() - 0.5f) * 6 * tfx) : 0;
      for (int q = 0; q < cw; q++) if (b & (0x8000 >> q)) for (int sy = 0; sy < scale; sy++) for (int sx = 0; sx < scale; sx++) g_blendpx(g, x + q * scale + sx + ox + dxj + jx, y + r * scale + sy, (col & 0xFFFFFF) | ((uint32_t)al << 24), 1); } }
}
static int up_cp(int cp) { return (cp >= 'a' && cp <= 'z') ? cp - 32 : cp; }
int g_textw(const char *s, int scale) { int n = 0; while (*s) { int cp = up_cp(next_cp(&s)); if (cp < 32 || cp > 255) cp = '?'; n += F1W[cp - 32] + 1; } return n * scale; }
int g_text(Gfx *g, int x, int y, const char *s, int scale, uint32_t c, int align) {
  int w = g_textw(s, scale); if (align == 1) x -= w / 2; else if (align == 2) x -= w;
  int ox = x;
  while (*s) {
    int cp = up_cp(next_cp(&s)); if (cp < 32 || cp > 255) cp = '?';
    glyph_fx(g, x, y, F1W[cp - 32], 16, F1[cp - 32], NULL, scale, c);
    x += (F1W[cp - 32] + 1) * scale;
  }
  return x - ox;
}
int g_textbw(const char *s) { int n = 0; while (*s) { int cp = up_cp(next_cp(&s)); if (cp < 32 || cp > 255) cp = '?'; n += F2W[cp - 32] + 2; } return n; }
/* big text: DIN Condensed, 24 rows */
int g_textb(Gfx *g, int x, int y, const char *s, uint32_t c, int align) {
  int w = g_textbw(s); if (align == 1) x -= w / 2; else if (align == 2) x -= w;
  int ox = x;
  while (*s) {
    int cp = up_cp(next_cp(&s)); if (cp < 32 || cp > 255) cp = '?';
    glyph_fx(g, x, y, F2W[cp - 32], 24, F2[cp - 32], NULL, 1, c);
    x += F2W[cp - 32] + 2;
  }
  return x - ox;
}
