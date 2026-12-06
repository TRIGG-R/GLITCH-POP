/* STUTTER:DNB — drum & bass, stutter FX et destruction sonore pour RG 40XXV (1 stick, 640x480, 8 LED) */
#pragma once
#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#define SW 640
#define SH 480
#define SR 44100
#define TAU 6.28318530718f
#define NTRK 5
enum { TK_KICK, TK_CLICK, TK_GLITCH, TK_DRUM, TK_SUB };
#define NSTEP 16
#define SUBDIV 4                       /* grille 4x plus fine: 64 cellules par mesure (1/64), 4 par pas de 1/16 */
#define NCELL (NSTEP * SUBDIV)
#define MAXSND 40

/* names = the labels printed on the console (physical A/B); SDL "a" is the physical B on this device */
enum { B_B = 1, B_A = 2, B_X = 4, B_Y = 8, B_L1 = 16, B_R1 = 32, B_SEL = 64, B_START = 128,
       B_MENU = 256, B_UP = 512, B_DOWN = 1024, B_LEFT = 2048, B_RIGHT = 4096, B_L2 = 8192, B_R2 = 16384, B_L3 = 32768 };

/* ---------- graphisme logiciel ---------- */
typedef struct { uint32_t *px; } Gfx;
uint32_t rgba(int r, int g, int b, int a);
uint32_t hsl(float h, float s, float l, float a);
void g_clear(Gfx *g, uint32_t c);
void g_rect(Gfx *g, int x, int y, int w, int h, uint32_t c);
void g_frame(Gfx *g, int x, int y, int w, int h, int th, uint32_t c);
void g_line(Gfx *g, float x0, float y0, float x1, float y1, float w, uint32_t c);
void g_disc(Gfx *g, float cx, float cy, float r, uint32_t c);
void g_circle(Gfx *g, float cx, float cy, float r, float w, uint32_t c);
void g_arc(Gfx *g, float cx, float cy, float r, float a0, float a1, float w, uint32_t c);
void g_glow(Gfx *g, float cx, float cy, float r, uint32_t c);
void g_blendpx(Gfx *g, int x, int y, uint32_t c, float k);
uint32_t g_over(uint32_t dst, uint32_t c);
int  g_text(Gfx *g, int x, int y, const char *s, int scale, uint32_t c, int align);
int  g_textw(const char *s, int scale);
int  g_textb(Gfx *g, int x, int y, const char *s, uint32_t c, int align);
int  g_textbw(const char *s);
void g_textfx(float a);

/* ---------- sons ---------- */
typedef struct { char name[20]; float *d; int n; float rate; } Snd;      /* d: stéréo entrelacé, n images */
typedef struct { Snd s[MAXSND]; int n; } Bank;
extern Bank BANK[NTRK];
extern const char *TRK_NAME[NTRK];
void banks_init(const char *dir);

/* ---------- moteur ---------- */
typedef struct {
  /* commandes (fil principal -> audio) */
  volatile int   sel[NTRK];                 /* son choisi par piste */
  volatile int   mute[NTRK];
  volatile float gain[NTRK];
  volatile float vol[NTRK];                 /* volume de piste (multiplicateur, 0..1.5) */
  /* générateur de lignes (style TB-3PO) */
  volatile float cut[NTRK], res[NTRK];       /* filtre passe-bas par piste (Hz, 0..0.9) */
  volatile int   sidechain, comp;            /* pompage du kick (%), compresseur maître (%) */
  volatile int   gen_rush;                    /* quantité de rush / coups fins (0..100) */
  volatile int   gen_style, gen_poly;          /* gen_poly: longueurs et vitesses de piste tirées dans des rapports de 4 (polymétrie) */
  volatile int   gen_density, gen_accent, gen_octs, gen_root, gen_scale, gen_mut, gen_scope;
  volatile uint8_t pat[NTRK][NCELL];        /* 0 vide, 1 normal, 2 accent; sub: 1+note */
  volatile int   playing;
  volatile float bpm;
  volatile float master;
  /* stick / stutter */
  volatile float sx, sy;                    /* stick de la piste choisie (affichage) */
  volatile float tsx[NTRK], tsy[NTRK];      /* stick de CHAQUE piste: -1..1, y vers le bas */
  volatile int   tfreeze[NTRK], treverse[NTRK], troll[NTRK], ttape[NTRK];   /* effets par piste */
  volatile int   curtrk;                    /* piste choisie (pour l'affichage et les rafales) */
  volatile float tds[NTRK];                 /* destruction de chaque piste */
  volatile int   freeze, reverse, roll, tapestop;
  /* état audio (lecture seule côté UI) */
  volatile int   step;                      /* 0..15 (piste 0, pour les effets) */
  volatile int   len[NTRK];                 /* longueur de motif par piste en pas de 1/16 (2..16): polymètre */
  volatile int   unit[NTRK];                /* grille par piste: cellules par pas d'édition (1 = 1/64 rush, 4 = 1/16, 16 = noires) */
  volatile int   rate_i[NTRK];              /* vitesse par piste (rapports de 2 et 4): 0 = /4, 1 = /2, 2 = x1, 3 = x2, 4 = x4 */
  volatile int   tstep[NTRK];               /* cellule courante par piste (0..63) */
  volatile int   pending[NTRK];             /* motif en attente, appliqué au prochain début de motif */
  volatile uint8_t pendpat[NTRK][NCELL];
  volatile int   resync;
  volatile float level;                     /* crête de sortie */
  volatile float destr;                     /* destruction effective 0..1 */
  volatile float slice_beats;               /* longueur de tranche courante */
  volatile int   stut_on;
  volatile float semis;
  volatile uint32_t hitflash[NTRK];         /* incrémenté à chaque déclenchement */
  float scope[1024]; volatile int scope_w; float tscope[NTRK][512];   /* per-track signal (after its filter, stutter and destruction): drives its own ring */
    /* oscilloscope */
} Eng;
extern Eng E;
void eng_init(void);
float eng_dirty_fc(float Ds);                /* cutoff (Hz) of the dirty LPF for a stick amount 0..1 */
void eng_audio(float *out, int frames);      /* stéréo entrelacé */
void eng_note(int trk, int note, int vel);   /* MIDI note on (channel 1..5 = track 0..4) */
void eng_note_off(int trk);                  /* MIDI note off: short release */
void eng_hit(int trk);                       /* déclenchement manuel */
void eng_hitv(int trk, int v);
void eng_rush(int type, int n, float d0, float d1, float amp);   /* rafale de batterie: 0 snare, 1 kick, 2 tom, 3 alterné; subdivisions/temps d0 -> d1 */
void eng_pattern_preset(int trk, int idx);
int  eng_pattern_nppresets(int trk);
void eng_pattern_random(int trk);
void eng_queue_preset(int trk, int idx);     /* appliqué au prochain début de motif de la piste */
void eng_resync(void);                       /* toutes les pistes repartent du pas 0 */
const char *eng_pattern_name(int trk, int idx);
void eng_quantize(int trk);                  /* recale les coups sur la grille de la piste */
void eng_gen_all(void);                      /* une tune de DnB complète: les 5 pistes */
void eng_filter_reset(int trk);
const char *eng_style_name(int i);
void eng_gen_new(int trk);                   /* nouvelle ligne aléatoire selon les réglages RANDOM */
void eng_gen_mutate(int trk);                /* mutation: une partie des pas est retirée au sort */
int  eng_sub_semis(int v);                   /* valeur de pas SUB -> demi-tons (-12..+24) */
int  eng_sub_v(int semis);
