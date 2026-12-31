/* GenLoss: cassette wear, noise, filter and pumping compressor.
 * Host-independent core. Author: Filliformes. License: MIT.
 * Design and sources: design-spec.md. */
#ifndef GENLOSS_H
#define GENLOSS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* X(ID, key, label, min, max, default, step, enum names or 0). Keys and enum order are append-only once released.
 * The first 16 are the two knob pages, in order; the rest is Settings. */
#define GL_PARAMS(X) \
 X(MIX,       "mix",        "Mix",        0, 1, 1, 0.01f,        0) \
 X(AGE,       "age",        "Tape Age",   0, 60, 12, 1,          0) \
 X(NOISE,     "noise",      "Noise",      0, 1, 0.15f, 0.01f,    0) \
 X(CRACKLE,   "crackle",    "Crackle",    0, 1, 0, 0.01f,        0) \
 X(WOW,       "wow",        "Wow",        0, 1, 0.15f, 0.01f,    0) \
 X(WOW_HZ,    "wow_rate",   "Wow Speed",  0.2f, 3, 0.5f, 0.05f,  0) \
 X(FLUTTER,   "flutter",    "Flutter",    0, 1, 0.10f, 0.01f,    0) \
 X(FLUT_HZ,   "flut_rate",  "Flut Speed", 4, 15, 7, 0.1f,        0) \
 X(GAIN_TYPE, "gain_type",  "Gain Type",  0, 2, 0, 1,            "Boost|Overdrive|Mello") \
 X(GAIN,      "gain",       "Gain",       0, 1, 0, 0.01f,        0) \
 X(SHAPE,     "filter",     "LP-BP-HP",   0, 1, 0, 0.01f,        0) \
 X(CUTOFF,    "cutoff",     "Cutoff",     0, 1, 1, 0.01f,        0) \
 X(LEVEL,     "comp_level", "Comp Level", -24, 12, 0, 0.5f,      0) \
 X(ATTACK,    "attack",     "Attack",     0, 1, 0.63f, 0.01f,    0) \
 X(RELEASE,   "release",    "Release",    0, 1, 0.50f, 0.01f,    0) \
 X(SUSTAIN,   "sustain",    "Sustain",    0, 1, 0, 0.01f,        0) \
 X(GATE,      "noise_gate", "Noise Gate", 0, 1, 1, 1,            "Off|On") \
 X(SPREAD,    "spread",     "Spread",     0, 1, 0.25f, 0.01f,        0) \
 X(DROPS,     "drops",      "Drops",      0, 1, 0, 1,            "Off|On") \
 X(SNAGS,     "snags",      "Snags",      0, 1, 0, 1,            "Off|On") \
 X(DRY,       "dry_type",   "Dry Type",   0, 1, 0, 1,            "Clean|Chorus") \
 X(CLASSIC,   "classic",    "Classic",    0, 1, 0, 0.01f,        0)

enum {
#define X(id,k,l,a,b,d,s,e) GL_##id,
    GL_PARAMS(X)
#undef X
    GL_COUNT
};
typedef struct { const char *key, *label; float min, max, def, step; const char *names; } gl_param_t;
extern const gl_param_t GL_INFO[GL_COUNT];

typedef struct genloss genloss_t;
genloss_t *gl_create(float sample_rate);                /* the only allocation */
void  gl_destroy(genloss_t *e);
void  gl_reset(genloss_t *e);                           /* silence, every knob landed on its value */
void  gl_seed(genloss_t *e, uint32_t seed);             /* right after gl_create: two copies then hiss and wobble differently */
void  gl_set(genloss_t *e, int id, float v);            /* clamped, enums rounded; realtime safe */
float gl_get(const genloss_t *e, int id);
void  gl_render(genloss_t *e, const float *in_l, const float *in_r, float *out_l, float *out_r, int n); /* +-1 = full scale; may be in place */

/* What a knob position means, for the display and the tests. */
float gl_noise_db(float knob);                          /* dBFS rms; -200 at 0 (off) */
float gl_cutoff_hz(float knob);                         /* 40 Hz to 20 kHz */
float gl_attack_ms(float knob);                         /* 0.1 to 50 ms */
float gl_release_ms(float knob);                        /* 40 to 1000 ms */
float gl_rate_hz(float knob);                           /* Classic: 24 to 1.5 kHz; off at 0 */
float gl_reduction_db(const genloss_t *e);              /* compressor gain now, 0 or negative */
#ifdef __cplusplus
}
#endif
#endif
