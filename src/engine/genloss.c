/* GenLoss: cassette wear, noise, filter and pumping compressor. Host-independent core.
 * Author: Filliformes. License: MIT.
 *
 *   in -> Gain -> tape curve -> transport -> tape loss, dropouts -> + hiss, crackle
 *      -> Compressor -> Level -> Mix -> Filter -> limiter -> out
 *
 * The dry signal rides the same transport as the wet one, so Mix never makes a comb. Dry Type "Chorus" is the exception:
 * Mix then blends the moving tape with the same tape standing still, before the loss, and everything after hears both.
 * Classic (a lower sample rate) sits after the dropouts, before the noise.
 * Adapted from GenLoss for MPC, Copyright (c) 2026 GreasyCratez, MIT (see LICENSE): the tape EQ table,
 * SmoothRnd (srnd), the drop and snag laws, the noise gate, the emphasis pair.
 * Adapted from Mello (Filliformes, MIT): the biased tanh of its MkII and Worn tapes, and for Gain Type "Mello" the whole of
 * those two: head bump, curve, treble.
 *
 * Rates: "ctl" = every 16 samples (0.36 ms). Every coefficient says its time constant and its rate. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "genloss.h"

#define CTL       16
#define RING      8192                  /* 186 ms */
#define MASK      (RING - 1)
#define PI        3.14159265f
#define NEUTRAL   0.25f                 /* the curves keep the level of a -12 dBFS peak */
#define COMP_THR  -35.0f                /* dBFS, fixed, from the reference pedal's manual */
#define COMP_REF  -12.0f                /* automatic makeup is worked out for this peak */
#define MAX_SWING 0.040f                /* s: the furthest the wow may pull the sound back */
#define SPREAD_S  0.0015f               /* s: the furthest Spread moves one side by itself */
#define MELLO_TRIM 0.84f                /* Gain Type "Mello": -1.5 dB, its bass makes a beat that much louder */
#define STEREO    0.25f                 /* Spread: below, the tape narrows to mono; above, the two sides come apart */
#define CEILING   0.9f                  /* -0.9 dBFS: where the limiter holds the peaks */
#define AHEAD     64                    /* 1.5 ms: how early it sees them; the sound comes out that much later */
#define ONE       (1 << 24)             /* its gain is added up in whole numbers, so that the sums never drift */
#define CHORUS_S  0.007f                /* s: the moving tape runs this much late in Dry Type "Chorus", or it would flange */

const gl_param_t GL_INFO[GL_COUNT] = {
#define X(id,k,l,a,b,d,s,e) {k, l, a, b, d, s, e},
    GL_PARAMS(X)
#undef X
};

/* ---------- small parts ---------- */
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float db2lin(float d) { return exp2f(d * 0.16609640f); }
static inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

/* a value worked out every control step, then drawn as a straight line over the 16 samples; exact when it rests */
typedef struct { float v, to, inc; } ramp_t;
static inline void aim(ramp_t *r, float to, int land) {
    r->v = land ? to : r->to;
    r->to = to;
    r->inc = (to - r->v) * (1.0f / CTL);
}
static inline float run1(ramp_t *r) { return r->v += r->inc; }

typedef struct { uint32_t s; } rng_t;
static inline float rnd(rng_t *r) {                     /* -1..1 */
    uint32_t x = r->s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; r->s = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}
static inline float uni(rng_t *r) { return 0.5f + 0.5f * rnd(r); }

/* smoothstep glides between random points; lengths and step in the same unit */
typedef struct { float a, b, ph, inv; } srnd_t;
static float srnd(srnd_t *s, rng_t *r, float lo, float hi, float step) {
    s->ph += step * s->inv;
    if (s->ph >= 1.0f || s->inv == 0.0f) {
        s->ph = 0.0f; s->a = s->b; s->b = rnd(r);
        s->inv = 1.0f / (lo + (hi - lo) * uni(r));
    }
    return s->a + (s->b - s->a) * s->ph * s->ph * (3.0f - 2.0f * s->ph);
}

static inline float ptanh(float x) {                    /* Mello's tanh: exactly +-1 from 3 on */
    if (x >= 3.0f) return 1.0f;
    if (x <= -3.0f) return -1.0f;
    float q = x * x;
    return x * (27.0f + q) / (27.0f + 9.0f * q);
}

/* Biased tanh without its aliases: the mean of the curve between two samples (Simpson), then one pole that gives back
 * the treble this mean removes (-0.04 dB at 10 kHz, -0.2 at 15). No delay, so the wet stays aligned with the dry. */
typedef struct { float u, f, y; } shaper_t;
static inline float shape(shaper_t *s, float x, float k, float b, float rest) {
    float u = k * x + b, f = ptanh(u);
    float v = (s->f + 4.0f * ptanh(0.5f * (u + s->u)) + f) * (1.0f / 6.0f) - rest;
    s->u = u; s->f = f;
    s->y = 1.8f * v - 0.8f * s->y;
    return s->y;
}
static float neutral_gain(float k, float b) {           /* output = input for a peak of NEUTRAL */
    return 2.0f * NEUTRAL / (ptanh(k * NEUTRAL + b) - ptanh(b - k * NEUTRAL));
}

typedef struct { float b0, b1, b2, a1, a2; } bqc_t;
typedef struct { double z1, z2; } bq_t;                 /* double: a 10 Hz high-pass in float rumbles, 20 steps of 16 bits on new tape */
static inline float bq(bq_t *s, const bqc_t *c, float x) {
    double y = (double)c->b0 * x + s->z1;
    s->z1 = (double)c->b1 * x - c->a1 * y + s->z2;
    s->z2 = (double)c->b2 * x - c->a2 * y;
    return (float)y;
}

/* two-pole TPT section, for the performance filter */
typedef struct { float ic1, ic2; } svf_t;
typedef struct { float a1, a2, a3, k; } svfc_t;
static inline float svf(svf_t *s, const svfc_t *c, float x, int high) {
    float v3 = x - s->ic2, v1 = c->a1 * s->ic1 + c->a2 * v3, v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    return high ? x - c->k * v1 - v2 : v2;
}

/* ---------- tape ages ---------- */
/* high-pass, low-pass, two peaks (Hz, dB, Q), then the trim that keeps pink noise at the same level (tests/probe.c, "age") */
typedef struct { float year, hp, hpq, lp, lpq, f1, g1, q1, f2, g2, q2, trim; } wear_t;
#define WEARS 8
static const wear_t WEAR[WEARS] = {
    {  0,  10, 0.71f, 19500, 0.71f, 200, 0,    0.7f, 3000,  0,    0.7f,  0 },     /* new */
    {  8,  32, 0.70f, 14500, 0.80f,  70, 3.0f, 1.1f, 6000, -2.0f, 1.0f,  0.5f },     /* reel */
    { 16,  35, 0.70f, 12500, 0.75f,  90, 2.5f, 1.0f, 8000, -1.5f, 0.7f,  0.7f },     /* 4-track */
    { 24,  50, 0.70f,  8200, 0.80f, 100, 2.5f, 0.9f, 4000, -2.0f, 0.8f,  1.2f },     /* personal player */
    { 32,  80, 0.80f,  6500, 0.85f, 140, 3.0f, 0.9f, 2200,  1.0f, 0.7f,  0.4f },     /* video tape, second copy */
    { 42, 110, 0.90f,  4500, 0.90f, 160, 3.5f, 0.9f, 1800,  2.0f, 0.7f, -0.2f },     /* third copy */
    { 52, 145, 0.90f,  3400, 1.10f, 330, 3.8f, 0.85f,1640, -1.0f, 1.3f,  0.5f },     /* on the way */
    { 60, 180, 0.90f,  2600, 1.30f, 700, 4.0f, 0.8f, 1500, -4.0f, 2.0f,  1.3f },     /* decayed */
};

/* ---------- the machine ---------- */
typedef struct {                        /* what fails on one side of the tape */
    float drop, drop_to, snag_ph, snag_inc, snag_amp, snag;
    int   drop_left;
    srnd_t crumble;
} fail_t;

struct genloss {
    float fs, ctl_s;                    /* sample rate, length of a control step in s */
    float p[GL_COUNT], s[GL_COUNT];     /* knobs, and the same smoothed */
    int   land;                         /* next control step: no glide */
    rng_t rng, rng2;                    /* the second one is for Spread, so that Spread 0 changes nothing */

    /* gain and tape curve */
    ramp_t g_in, g_out, od, od_k, od_b, od_rest, od_m, tm;
    float tk, tb, trest;
    ramp_t mono;                        /* 1 = one track of tape for both sides */
    ramp_t lift, soft;                  /* Gain Type "Mello": its bass lift and its soft treble */
    bqc_t liftc; bq_t lifts[2];
    float soft_a, softs[2];
    shaper_t sod[2], stape[2];
    float pre_a, pre[2], de[2], dcr, dcx[2], dcy[2];

    /* transport */
    float ring[4][RING];                /* wet L R, dry L R */
    int   w;
    float amp_w, amp_f, amp_s, ph_w, ph_f, late, delay[2], delay_inc[2];
    float wander;                       /* how irregular the wobble is; follows Age */
    srnd_t rw1, rw2, rw3, rf, ram, rs[2];
    float am, am_inc;

    /* loss and failures */
    float eq_year, trim;
    bqc_t eqc[4], eq_to[4], eq_inc[4]; bq_t eq[2][4];
    int   eq_moves;
    fail_t fail[2];
    float drop_g[2], drop_inc[2], dlp_a, dlp[2];

    /* Classic */
    float cl, cl_ph, cl_inc, cl_x[2], cl_hold[2];

    /* noise */
    float hiss, hiss_a, hiss_n, wide, same, hlp[2],  gate, gate_up, gate_down;
    int   gate_hold, gate_n;
    float ck_env, ck_dec, ck_a, ck_z[2], ck_l, ck_r, ck_g, ck_rate, ck_amp;

    /* compressor */
    float pk, pk_dec, over, gr, att, rel;   /* over: dB above the threshold, smoothed by Attack and Release */
    ramp_t slope, post;

    /* mix and filter */
    ramp_t mix, move;                   /* move: how much of the moving tape against the still one */
    float lim, lim_up;                  /* output limiter: the gain it needs, and how fast that comes back */
    int   lim_hold, lim_n, lim_at;
    int32_t box[2][AHEAD / 2], sum[2];  /* two moving means of 32: the gain bends, it never steps */
    float late_out[2][AHEAD];
    float move_g, raw, lp_w, hp_w, lp_in[2];         /* lp_in: the last sample that reached the low-pass */
    svfc_t lpc[3], hpc[3]; svf_t lps[2][3], hps[2][3];
};

float gl_noise_db(float v)   { return v < 0.005f ? -200.0f : -90.0f + 62.0f * (v - 0.01f) / 0.99f; }
float gl_cutoff_hz(float v)  { return 40.0f * powf(500.0f, clampf(v, 0, 1)); }
float gl_attack_ms(float v)  { return 0.1f * powf(500.0f, clampf(v, 0, 1)); }
float gl_release_ms(float v) { return 40.0f * powf(25.0f, clampf(v, 0, 1)); }
float gl_rate_hz(float v)    { return 24000.0f * exp2f(-4.0f * clampf(v, 0, 1)); }
float gl_reduction_db(const genloss_t *e) { return e->gr; }

static void eq_design(genloss_t *e, bqc_t *out, float year) {
    int i = 0;
    while (i < WEARS - 2 && year > WEAR[i + 1].year) i++;
    const wear_t *a = &WEAR[i], *b = a + 1;
    float t = clampf((year - a->year) / (b->year - a->year), 0, 1);
#define LOGI(x) (a->x * powf(b->x / a->x, t))
#define LINI(x) lerp(a->x, b->x, t)
    float f[4] = {LOGI(hp), LOGI(lp), LOGI(f1), LOGI(f2)}, q[4] = {LINI(hpq), LINI(lpq), LINI(q1), LINI(q2)};
    float g[4] = {0, 0, LINI(g1), LINI(g2)};
    e->trim = db2lin(LINI(trim));
#undef LOGI
#undef LINI
    for (int k = 0; k < 4; k++) {                       /* RBJ cookbook */
        float w = 2.0f * PI * clampf(f[k], 5.0f, 0.45f * e->fs) / e->fs, c = cosf(w), al = sinf(w) / (2.0f * q[k]);
        float A = exp2f(g[k] * 0.083048202f), a0 = 1.0f + (k < 2 ? al : al / A), n = 1.0f / a0;
        bqc_t *o = &out[k];
        if (k == 0)      { o->b0 = 0.5f * (1 + c) * n; o->b1 = -(1 + c) * n; o->b2 = o->b0; o->a2 = (1 - al) * n; }
        else if (k == 1) { o->b0 = 0.5f * (1 - c) * n; o->b1 = (1 - c) * n;  o->b2 = o->b0; o->a2 = (1 - al) * n; }
        else { o->b0 = (1 + al * A) * n; o->b1 = -2 * c * n; o->b2 = (1 - al * A) * n; o->a2 = (1 - al / A) * n; }
        o->a1 = -2 * c * n;
    }
    e->eq_year = year;
}

static void filter_design(svfc_t *c, float hz, float fs) {      /* three sections = 6-pole Butterworth, -3 dB at hz */
    static const float K[3] = {1.9318517f, 1.4142136f, 0.5176381f};
    float g = tanf(PI * clampf(hz, 5.0f, 20000.0f) / fs);
    for (int i = 0; i < 3; i++) {
        c[i].k = K[i]; c[i].a1 = 1.0f / (1.0f + g * (g + K[i]));
        c[i].a2 = g * c[i].a1; c[i].a3 = g * c[i].a2;
    }
}

/* Dropouts, crumble and snags of one side, every control step. fd, fs: how bad, 0 = none. Returns the gain. */
static float failures(fail_t *q, rng_t *r, float fd, float fs, float mix, float dt) {
    float cr = srnd(&q->crumble, r, 0.004f, 0.025f, dt);
    if (q->drop_left > 0) { if (--q->drop_left == 0) q->drop_to = 1.0f; }
    else if (fd > 0.0f && uni(r) < (0.15f + 2.2f * fd * fd * fd) * fd * 1.5f * dt) {
        q->drop_to = 1.0f - fminf(1.0f, 0.35f + 0.8f * fd * uni(r));
        q->drop_left = 1 + (int)((0.02f + 0.25f * uni(r) * (0.3f + fd)) / dt);
    }
    if (fd <= 0.0f) q->drop_to = 1.0f;
    q->drop += (q->drop_to - q->drop) * (q->drop_to < q->drop ? 0.0870f : 0.0239f);     /* per ctl: 4 ms down, 15 ms back */
    float thr = 1.0f - 0.6f * fd, cb = fmaxf(0.0f, fabsf(cr) - thr) / (1.0f - thr + 0.05f);
    if (q->snag_ph < 1.0f) {
        q->snag = q->snag_amp * 4.0f * q->snag_ph * (1.0f - q->snag_ph);
        q->snag_ph += q->snag_inc;
    } else {
        q->snag = 0.0f;
        if (fs > 0.0f && uni(r) < (0.1f + 1.6f * fs * fs) * fs * 1.5f * dt) {
            q->snag_ph = 0.0f;
            q->snag_inc = dt / (0.03f + 0.1f * uni(r));
            q->snag_amp = (0.0003f + 0.003f * fs) * (0.3f + 0.7f * uni(r)) * mix;
        }
    }
    return q->drop * (1.0f - 0.7f * fd * cb);
}

/* ---------- every 16 samples ---------- */
static void control(genloss_t *e) {
    const float dt = e->ctl_s;
    for (int i = 0; i < GL_COUNT; i++) {                /* 20 ms glide, 80 for Age, then exactly the value */
        float d = e->p[i] - e->s[i], span = GL_INFO[i].max - GL_INFO[i].min;
        if (e->land || fabsf(d) < 1e-4f * span) e->s[i] = e->p[i];
        else e->s[i] += d * (i == GL_AGE ? 0.00453f : 0.0180f);
    }
    const float *s = e->s;
    const float old = s[GL_AGE] / 60.0f;

    /* Gain. Boost: up to +18 dB onto the tape, half of it given back, so it is louder and thicker.
     * Overdrive: Mello's MkII curve, its bias removed through the same gain (Mello left 0.15 of DC).
     * Mello: its own tape, from MkII at the bottom of the knob to Worn with full Saturation at the top. */
    const float g = s[GL_GAIN], in = clampf(g / 0.12f, 0, 1);                   /* fades in, so Gain 0 is clean in every type */
    const float shaped = clampf(s[GL_GAIN_TYPE], 0, 1), mello = clampf(s[GL_GAIN_TYPE] - 1.0f, 0, 1);
    const int land = e->land;
    aim(&e->od, shaped * in, land);
    float boost = 18.0f * g * (1.0f - shaped);
    aim(&e->g_in, db2lin(boost), land); aim(&e->g_out, db2lin(-0.5f * boost), land);
    float k = 1.0f + 19.0f * g * g, b = fminf((0.04f + 0.06f * g) * k, 0.35f);  /* more bias would gate quiet sounds */
    float mk = 1.0f + 10.1f * g * g, mb = 0.15f + 0.07f * g;
    k = lerp(k, mk, mello); b = lerp(b, mb, mello);
    aim(&e->od_k, k, land); aim(&e->od_b, b, land);
    aim(&e->od_rest, ptanh(b), land); aim(&e->od_m, neutral_gain(k, b) * lerp(1.0f, MELLO_TRIM, mello), land);
    float bump = 4.5f + 4.0f * g, roll = 0.35f + 0.20f * g;                     /* dB at 120 Hz; share of a one-pole low-pass */
    aim(&e->lift, (db2lin(bump) - 1.0f) * mello * in, land); aim(&e->soft, roll * mello * in, land);
    e->soft_a = 0.4f * roll;                            /* per sample: 1.1 to 1.7 kHz */
    if (e->lift.v <= 0.0f && e->lift.to <= 0.0f) { memset(e->lifts, 0, sizeof e->lifts); e->softs[0] = e->softs[1] = 0.0f; }

    /* Tape curve: from nearly clean to Mello's Worn (bias 0.22) */
    e->tk = 0.7f + 4.3f * old * sqrtf(old);
    e->tb = 0.04f + 0.18f * old;
    e->trest = ptanh(e->tb);
    aim(&e->tm, neutral_gain(e->tk, e->tb), land);
    if (land) for (int c = 0; c < 2; c++) {             /* the curves start at rest: no step out of silence */
        e->stape[c].u = e->tb; e->stape[c].f = e->trest;
        e->sod[c].u = b; e->sod[c].f = e->od_rest.v;
    }
    if (e->eq_moves) { memcpy(e->eqc, e->eq_to, sizeof e->eqc); e->eq_moves = 0; }
    if (land) eq_design(e, e->eqc, s[GL_AGE]);
    else if (e->eq_year != s[GL_AGE]) {                 /* straight lines between two stable filters stay stable */
        eq_design(e, e->eq_to, s[GL_AGE]);
        for (int n = 0; n < 4; n++) {
            const bqc_t *t = &e->eq_to[n], *f = &e->eqc[n]; bqc_t *d = &e->eq_inc[n];
            d->b0 = (t->b0 - f->b0) * (1.0f / CTL); d->b1 = (t->b1 - f->b1) * (1.0f / CTL); d->b2 = (t->b2 - f->b2) * (1.0f / CTL);
            d->a1 = (t->a1 - f->a1) * (1.0f / CTL); d->a2 = (t->a2 - f->a2) * (1.0f / CTL);
        }
        e->eq_moves = 1;
    }

    /* Transport. Depth is in cents, so Speed does not change it. New tape swings regularly, old tape wanders. */
    float still = s[GL_DRY], mix = s[GL_MIX] + (1.0f - s[GL_MIX]) * still;     /* Chorus: all of it is tape, at full depth */
    aim(&e->move, 1.0f + (s[GL_MIX] - 1.0f) * still, land);
    aim(&e->mono, clampf(1.0f - s[GL_SPREAD] / STEREO, 0, 1), land);
    e->move_g = 1.0f + e->move.v * (1.0f - e->move.v);      /* +2 dB half way, where the two partly cancel */
    float cw = 80.0f * powf(s[GL_WOW], 1.6f) * mix, cf = 25.0f * powf(s[GL_FLUTTER], 1.4f) * mix;
    float step = 0.010f * dt;                           /* 1 % of speed: turning Wow or Age bends the pitch only a little */
    float r = 0.3f + 0.6f * old, lim = step / (2.0f * e->amp_w + 0.001f);
    if (!land && fabsf(r - e->wander) > lim) r = e->wander + (r > e->wander ? lim : -lim);
    e->wander = r;
    float even = 1.0f / sqrtf((1 - r) * (1 - r) + r * r);        /* same rms at any age */
    float reach = even * ((1 - r) + 2.1f * r);          /* furthest the mixed wobble can go */
    const float C = 5.7762265e-4f / (2.0f * PI);        /* cents to a delay amplitude, times 1/Hz */
    float want = cw * C / s[GL_WOW_HZ];
    if (want * reach > MAX_SWING) want = MAX_SWING / reach;
    e->amp_w = e->land ? want : e->amp_w + clampf(want - e->amp_w, -step, step);
    float hz = s[GL_WOW_HZ];
    if (e->amp_w * hz > cw * C) hz = clampf(cw * C / (e->amp_w + 1e-9f), 0.1f, hz);     /* never deeper than asked meanwhile */
    e->amp_f = cf * C / s[GL_FLUT_HZ];
    float drift = 1.0f + 0.15f * srnd(&e->rw3, &e->rng, 1.0f, 3.0f, hz * dt);
    e->ph_w += hz * drift * dt; if (e->ph_w >= 1.0f) e->ph_w -= 1.0f;
    e->ph_f += s[GL_FLUT_HZ] * dt; if (e->ph_f >= 1.0f) e->ph_f -= 1.0f;
    float ww = srnd(&e->rw1, &e->rng, 0.25f, 0.6f, hz * dt) * 0.7f + srnd(&e->rw2, &e->rng, 0.1f, 0.3f, hz * dt) * 0.3f;
    float ff = srnd(&e->rf, &e->rng, 0.25f, 0.6f, s[GL_FLUT_HZ] * dt);
    float wow = even * ((1 - r) * sinf(2 * PI * e->ph_w) + 2.1f * r * ww);
    float flu = even * ((1 - r) * sinf(2 * PI * e->ph_f) + 2.1f * r * ff);

    /* Failures: only past 38 years. Spread gives the right side its own. */
    float f = clampf((s[GL_AGE] - 38.0f) / 22.0f, 0, 1) * 0.75f, fd = f * s[GL_DROPS], fs = f * s[GL_SNAGS], sp = clampf((s[GL_SPREAD] - STEREO) / (1.0f - STEREO), 0, 1);
    float dg[2], own[2];
    dg[0] = failures(&e->fail[0], &e->rng, fd, fs, mix, dt);
    dg[1] = failures(&e->fail[1], &e->rng2, fd, fs, mix, dt);
    dg[1] = dg[0] + (dg[1] - dg[0]) * sp;
    float snag[2] = {e->fail[0].snag, e->fail[0].snag + (e->fail[1].snag - e->fail[0].snag) * sp};
    for (int c = 0; c < 2; c++) own[c] = srnd(&e->rs[c], &e->rng2, 0.25f, 0.6f, hz * dt);
    want = fminf(0.35f * e->amp_w, SPREAD_S) * sp * sp;     /* squared: a little is a little */
    e->amp_s = e->land ? want : e->amp_s + clampf(want - e->amp_s, -step, step);
    want = s[GL_DRY] > 0.5f ? CHORUS_S : 0.0f;
    e->late = e->land ? want : e->late + clampf(want - e->late, -step, step);

    float back = e->amp_w * (reach + wow) + e->amp_f * (reach + flu);
    for (int c = 0; c < 2; c++) {
        float to = clampf(2.0f + e->fs * (back + snag[c] + (e->late + e->amp_s * (1.0f + own[c]))), 2.0f, (float)(RING - 64));
        if (e->land) { e->delay[c] = to; e->drop_g[c] = dg[c]; }
        e->delay_inc[c] = (to - e->delay[c]) * (1.0f / CTL);
        e->drop_inc[c] = (dg[c] - e->drop_g[c]) * (1.0f / CTL);
    }
    float am = 1.0f + 0.2f * s[GL_FLUTTER] * srnd(&e->ram, &e->rng, 0.2f, 0.6f, s[GL_FLUT_HZ] * dt);
    if (e->land) e->am = am;
    e->am_inc = (am - e->am) * (1.0f / CTL);

    /* Noise */
    e->hiss = s[GL_NOISE] < 0.005f ? 0.0f : db2lin(gl_noise_db(s[GL_NOISE])) * e->hiss_n;
    e->wide = sp; e->same = sqrtf(1.0f - sp * sp);      /* mono, as from a tape; Spread opens it, at the same level */
    float c = s[GL_CRACKLE];
    e->ck_rate = c < 0.005f ? 0.0f : 0.3f + 6.7f * c * sqrtf(c);
    e->ck_amp = db2lin(-45.0f + 25.0f * c);
    if (e->ck_env < 1e-4f * e->ck_amp && uni(&e->rng) < e->ck_rate * dt) {
        float a = uni(&e->rng), pan = 0.35f * rnd(&e->rng) * sp;
        e->ck_env = e->ck_amp * (0.25f + 0.75f * a * a);
        e->ck_dec = expf(-1.0f / ((0.0004f + 0.0014f * uni(&e->rng)) * e->fs));
        e->ck_a = 1.0f - expf(-2 * PI * (900.0f + 2600.0f * uni(&e->rng)) / e->fs);
        e->ck_l = 1.0f - pan; e->ck_r = 1.0f + pan;
    }

    /* Compressor: Sustain is the ratio, 1:1 at 0 to infinity:1 at 1. Makeup gives back 0.9 of the reduction at -12 dBFS:
     * measured on a beat, the loudness then stays within 1 dB over the whole knob. */
    aim(&e->slope, s[GL_SUSTAIN], land);
    e->att = 1.0f - expf(-1000.0f / (gl_attack_ms(s[GL_ATTACK]) * e->fs));      /* per sample */
    e->rel = 1.0f - expf(-1000.0f / (gl_release_ms(s[GL_RELEASE]) * e->fs));
    float up = 0.9f * s[GL_SUSTAIN] * (COMP_REF - COMP_THR);
    aim(&e->post, db2lin(s[GL_LEVEL] + up), land);
    float down = db2lin(-up);                           /* the Noise knob means the same level at any Sustain */
    e->hiss *= down; e->ck_g = down;

    aim(&e->mix, mix, land);

    /* Classic: fades in over the first 3 % of the knob; starts from the sound, not from an old step */
    float cl = clampf(s[GL_CLASSIC] / 0.03f, 0, 1);
    if (e->cl <= 0.0f) e->cl_ph = 0.0f;
    e->cl = cl;
    e->cl_inc = gl_rate_hz(s[GL_CLASSIC]) / e->fs;

    /* Filter: LP at 0, band-pass 1.5 octaves wide at 0.5, HP at 1. Fully open it is out of the path.
     * It comes and goes in 10 ms of time, never part way at rest: half a filter against the plain sound is a notch. */
    float fc = gl_cutoff_hz(s[GL_CUTOFF]), lo = fc * 0.35355339f, t = s[GL_SHAPE] * 2.0f, lp, hp;
    if (t <= 1.0f) { lp = fc; hp = 10.0f * powf(lo * 0.1f, t); }
    else { t -= 1.0f; lp = fc * powf(20000.0f / fc, t); hp = lo * powf(fmaxf(lo, fminf(fc, 9000.0f)) / lo, t); }
    const float fade = CTL / (0.010f * e->fs);
    float lw = lp < 19999.0f ? (land ? 1.0f : e->lp_w + fade) : (land ? 0.0f : e->lp_w - fade);
    float hw = hp > 10.001f  ? (land ? 1.0f : e->hp_w + fade) : (land ? 0.0f : e->hp_w - fade);
    lw = clampf(lw, 0, 1); hw = clampf(hw, 0, 1);
    if (lw > 0.0f) filter_design(e->lpc, lp, e->fs); else memset(e->lps, 0, sizeof e->lps);
    if (lw > 0.0f && e->lp_w <= 0.0f)                   /* it comes in full, not empty: leaving "Open" would tick */
        for (int c2 = 0; c2 < 2; c2++) for (int k = 0; k < 3; k++) e->lps[c2][k].ic2 = e->lp_in[c2];
    if (hw > 0.0f) filter_design(e->hpc, hp, e->fs); else memset(e->hps, 0, sizeof e->hps);
    e->lp_w = lw; e->hp_w = hw;
    e->land = 0;
}

/* ---------- audio ---------- */
static inline float tape(genloss_t *e, int c, float x) {
    x *= e->g_in.v;
    if (e->lift.v > 0.0f) x += e->lift.v * bq(&e->lifts[c], &e->liftc, x);
    if (e->od.v > 0.0f) x = lerp(x, e->od_m.v * shape(&e->sod[c], x, e->od_k.v, e->od_b.v, e->od_rest.v), e->od.v);
    if (e->soft.v > 0.0f) { e->softs[c] += e->soft_a * (x - e->softs[c]); x += e->soft.v * (e->softs[c] - x); }
    e->pre[c] += e->pre_a * (x - e->pre[c]);
    float y = e->tm.v * shape(&e->stape[c], x + (x - e->pre[c]), e->tk, e->tb, e->trest);  /* +6 dB of treble onto the tape */
    y = (y + (1.0f - e->pre_a) * e->de[c]) / (2.0f - e->pre_a);                          /* and exactly back */
    e->de[c] += e->pre_a * (y - e->de[c]);
    float o = y - e->dcx[c] + e->dcr * e->dcy[c];
    e->dcx[c] = y; e->dcy[c] = o;
    return o * e->g_out.v;
}

static inline float head(const float *b, int i, float f) {      /* Hermite, f = fraction towards newer */
    float m = b[(i - 1) & MASK], a = b[i & MASK], z = b[(i + 1) & MASK], y = b[(i + 2) & MASK];
    float c1 = 0.5f * (z - m), c2 = m - 2.5f * a + 2.0f * z - 0.5f * y, c3 = 0.5f * (y - m) + 1.5f * (a - z);
    return ((c3 * f + c2) * f + c1) * f + a;
}

static inline float sane(float x) {                     /* one bad sample would stay in the filters for good; -ffast-math removes isnan */
    uint32_t u; memcpy(&u, &x, 4);
    return (u & 0x7f800000u) == 0x7f800000u ? 0.0f : clampf(x, -8.0f, 8.0f);
}
static inline float safety(float y) {                   /* untouched up to 0.9, never above 1 */
    float a = fabsf(y);
    if (a <= 0.9f) return y;
    a = 0.9f + 0.1f * ptanh((a - 0.9f) * 10.0f);
    return y < 0.0f ? -a : a;
}

static void run(genloss_t *e, const float *il, const float *ir, float *ol, float *or_, int n) {
    for (int i = 0; i < n; i++) {
        float x[2] = {sane(il[i]), sane(ir[i])}, dry[2], y[2];
        const int w = e->w;
        run1(&e->g_in); run1(&e->g_out); run1(&e->od); run1(&e->od_k); run1(&e->od_b); run1(&e->od_rest); run1(&e->od_m); run1(&e->tm); run1(&e->lift); run1(&e->soft);
        const float mix = run1(&e->mix), move = run1(&e->move);
        if (e->eq_moves) for (int k = 0; k < 4; k++) {
            bqc_t *q = &e->eqc[k]; const bqc_t *d = &e->eq_inc[k];
            q->b0 += d->b0; q->b1 += d->b1; q->b2 += d->b2; q->a1 += d->a1; q->a2 += d->a2;
        }
        const float mono = run1(&e->mono), mid = 0.5f * (x[0] + x[1]);          /* only the tape: Mix still brings back the input as it came */
        for (int c = 0; c < 2; c++) {
            e->ring[c][w] = tape(e, c, mono >= 1.0f ? mid : x[c] + (mid - x[c]) * mono);
            e->ring[2 + c][w] = x[c];
        }

        e->am += e->am_inc;
        float det = 0.0f, held = -1.0f;
        if (e->cl > 0.0f && (e->cl_ph += e->cl_inc) >= 1.0f) { e->cl_ph -= 1.0f; held = e->cl_ph / e->cl_inc; }
        for (int c = 0; c < 2; c++) {
            e->delay[c] += e->delay_inc[c]; e->drop_g[c] += e->drop_inc[c];
            int di = (int)e->delay[c];
            float fr = 1.0f - (e->delay[c] - (float)di);    /* position w - delay = (w - di - 1) + fr */
            int at = w - di - 1;
            if (fr >= 1.0f) { fr = 0.0f; at++; }
            dry[c] = mix < 1.0f ? head(e->ring[2 + c], at, fr) : 0.0f;
            float v = head(e->ring[c], at, fr) * e->am;
            if (move < 1.0f) v = (e->ring[c][w] + (v - e->ring[c][w]) * move) * e->move_g;
            for (int k = 0; k < 4; k++) v = bq(&e->eq[c][k], &e->eqc[k], v);
            v *= e->trim;
            e->dlp[c] += e->dlp_a * (v - e->dlp[c]);
            y[c] = e->drop_g[c] * (v + (1.0f - e->drop_g[c]) * (e->dlp[c] - v));    /* a dropout loses treble too */
            if (e->cl > 0.0f) {                         /* sample and hold at the lower rate. Each output sample is the mean of the
                                                         * steps inside it: they do not jitter on our own rate */
                float o = e->cl_hold[c];
                if (held >= 0.0f) {
                    float z = y[c] + (e->cl_x[c] - y[c]) * held;    /* the sound at the instant it was sampled */
                    o += (z - o) * held;
                    e->cl_hold[c] = z;
                }
                e->cl_x[c] = y[c];
                y[c] += (o - y[c]) * e->cl;
            } else e->cl_x[c] = e->cl_hold[c] = y[c];   /* so that it starts from the sound, not from an old step */
            det = fmaxf(det, fabsf(y[c]));
        }
        e->w = (w + 1) & MASK;

        /* the gate follows the input: open above -60 dBFS, holds 0.3 s, then fades in about 0.5 s */
        if (e->p[GL_GATE] < 0.5f || fabsf(x[0]) > 0.001f || fabsf(x[1]) > 0.001f) e->gate_hold = e->gate_n;
        else if (e->gate_hold > 0) e->gate_hold--;
        e->gate += e->gate_hold > 0 ? e->gate_up * (1.0f - e->gate) : -e->gate_down * e->gate;
        float ng = e->gate < 1e-5f ? 0.0f : e->gate;

        float ck = 0.0f;
        if (e->ck_env > 1e-7f || fabsf(e->ck_z[1]) > 1e-7f) {
            e->ck_z[0] += e->ck_a * (rnd(&e->rng) * e->ck_env * 3.0f - e->ck_z[0]);
            e->ck_z[1] += e->ck_a * (e->ck_z[0] - e->ck_z[1]);
            e->ck_env *= e->ck_dec;
            ck = e->ck_z[1] * ng * e->ck_g;
        }
        if (e->hiss > 0.0f) {
            float h[2];
            for (int c = 0; c < 2; c++) {
                float q = rnd(&e->rng);
                e->hlp[c] += e->hiss_a * (q - e->hlp[c]);
                h[c] = e->hiss * ng * (0.35f * q + e->hlp[c]);
            }
            y[0] += h[0]; y[1] += h[0] * e->same + h[1] * e->wide;
        }
        y[0] += ck * e->ck_l; y[1] += ck * e->ck_r;

        /* compressor: linked peak, in dB; it heard the music without the noise */
        float lv = 6.0205999f * log2f(det + 1e-6f);
        e->pk = lv > e->pk ? lv : fmaxf(lv, e->pk - e->pk_dec);
        float over = e->pk - COMP_THR;                  /* 6 dB of knee */
        over = over <= -3.0f ? 0.0f : over < 3.0f ? (over + 3.0f) * (over + 3.0f) * (1.0f / 12.0f) : over;
        e->over += (over > e->over ? e->att : e->rel) * (over - e->over);
        e->gr = -e->over * run1(&e->slope);             /* the ratio after the timing: Sustain and its makeup move together */
        float g = db2lin(e->gr) * run1(&e->post);

        /* at Mix 0 the untouched input takes over in 10 ms */
        if (mix <= 0.0f) e->raw = fminf(1.0f, e->raw + 0.00227f); else e->raw = fmaxf(0.0f, e->raw - 0.00227f);
        for (int c = 0; c < 2; c++) {
            float o = dry[c] + (y[c] * g - dry[c]) * mix;
            o += (x[c] - o) * e->raw;
            if (e->raw >= 1.0f) o = x[c];
            if (e->hp_w > 0.0f) {
                float v = o;
                for (int k = 0; k < 3; k++) v = svf(&e->hps[c][k], &e->hpc[k], v, 1);
                o += (v - o) * e->hp_w;
            }
            e->lp_in[c] = o;
            if (e->lp_w > 0.0f) {
                float v = o;
                for (int k = 0; k < 3; k++) v = svf(&e->lps[c][k], &e->lpc[k], v, 0);
                o += (v - o) * e->lp_w;
            }
            y[c] = o;
        }

        /* Limiter: Sustain lifts the start of a kick up to 15 dB over full scale before Attack has closed. Clipping it there
         * made bass gritty. This one sees it coming, holds 12 ms (a half wave of 42 Hz) and comes back in 100. */
        float top = fmaxf(fabsf(y[0]), fabsf(y[1])), need = top > CEILING ? CEILING / top : 1.0f;
        if (need <= e->lim) { e->lim = need; e->lim_hold = need < 1.0f ? AHEAD + e->lim_n : 0; }
        else {
            if (need < 1.0f && e->lim_hold < AHEAD) e->lim_hold = AHEAD;        /* a smaller peak is still on its way out */
            if (e->lim_hold > 0) e->lim_hold--;
            else { e->lim += e->lim_up * (1.0f - e->lim); if (e->lim > 0.9999f) e->lim = 1.0f; }
        }
        int32_t v = (int32_t)(e->lim * (float)ONE);
        const int at = e->lim_at, bx = at & (AHEAD / 2 - 1);
        for (int k = 0; k < 2; k++) { e->sum[k] += v - e->box[k][bx]; e->box[k][bx] = v; v = e->sum[k] / (AHEAD / 2); }
        const float gain = (float)v * (1.0f / ONE);
        const float plain = e->hp_w > 0.0f || e->lp_w > 0.0f ? 0.0f : e->raw;           /* Mix 0, filter open: the input itself, not late */
        for (int c = 0; c < 2; c++) {
            float o = safety(e->late_out[c][at] * gain);
            e->late_out[c][at] = y[c];
            if (plain >= 1.0f) o = x[c]; else o += (x[c] - o) * plain;
            if (c) or_[i] = o; else ol[i] = o;
        }
        e->lim_at = (at + 1) & (AHEAD - 1);
    }
}

void gl_render(genloss_t *e, const float *il, const float *ir, float *ol, float *or_, int n) {
#if defined(__aarch64__)                                /* no slow denormals; the host's setting comes back after */
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr | (1ull << 24)));
#endif
    while (n > 0) {
        int m = n < CTL ? n : CTL;                      /* hosts send multiples of 16 */
        control(e);
        run(e, il, ir, ol, or_, m);
        il += m; ir += m; ol += m; or_ += m; n -= m;
    }
#if defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" : : "r"(fpcr));
#endif
}

/* ---------- life ---------- */
void gl_reset(genloss_t *e) {
    float fs = e->fs, p[GL_COUNT];
    memcpy(p, e->p, sizeof p);
    memset(e, 0, sizeof *e);
    memcpy(e->p, p, sizeof p);
    memcpy(e->s, p, sizeof p);
    e->fs = fs; e->ctl_s = CTL / fs; e->land = 1; e->rng.s = 0x2468ACEu; e->rng2.s = 0x1357BDFu;
    e->pre_a = 1.0f - expf(-2 * PI * 3000.0f / fs);
    {                                                   /* band-pass at 120 Hz, Q 1: added to the sound it is Mello's bump (peak, Q 0.7) */
        float w = 2 * PI * 120.0f / fs, al = sinf(w) * 0.5f, n = 1.0f / (1.0f + al);
        e->liftc.b0 = al * n; e->liftc.b2 = -al * n; e->liftc.a1 = -2.0f * cosf(w) * n; e->liftc.a2 = (1.0f - al) * n;
    }
    e->dcr = 1.0f - 2 * PI * 5.0f / fs;                 /* 5 Hz */
    e->dlp_a = 1.0f - expf(-2 * PI * 1500.0f / fs);
    e->hiss_a = 1.0f - expf(-2 * PI * 4000.0f / fs);
    e->hiss_n = 1.7320508f / sqrtf(0.1225f + e->hiss_a / (2 - e->hiss_a) + 0.7f * e->hiss_a);   /* rms 1 */
    e->gate_n = (int)(0.3f * fs);
    for (int k = 0; k < 2; k++) { for (int i = 0; i < AHEAD / 2; i++) e->box[k][i] = ONE; e->sum[k] = AHEAD / 2 * ONE; }
    e->lim = 1.0f; e->lim_n = (int)(0.012f * fs); e->lim_up = 1.0f - expf(-1.0f / (0.1f * fs));
    e->gate_up = 1.0f - expf(-1.0f / (0.003f * fs));
    e->gate_down = 1.0f - expf(-1.0f / (0.12f * fs));
    for (int c = 0; c < 2; c++) e->fail[c].drop = e->fail[c].drop_to = e->fail[c].snag_ph = e->drop_g[c] = 1.0f;
    e->am = 1.0f; e->eq_year = -1.0f;
    e->pk = -120.0f; e->pk_dec = 8.6858896f / (0.010f * fs);    /* peak falls with a 10 ms time constant */
}

genloss_t *gl_create(float fs) {
    genloss_t *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->fs = fs > 8000.0f ? fs : 44100.0f;
    for (int i = 0; i < GL_COUNT; i++) e->p[i] = GL_INFO[i].def;
    gl_reset(e);
    return e;
}
void gl_destroy(genloss_t *e) { free(e); }
void gl_seed(genloss_t *e, uint32_t seed) {
    e->rng.s = (seed * 2654435761u) | 1u;
    e->rng2.s = (e->rng.s ^ 0x5A3C19E7u) * 1664525u | 1u;
}

void gl_set(genloss_t *e, int id, float v) {
    if (id < 0 || id >= GL_COUNT || !(v > -1e9f && v < 1e9f)) return;
    const gl_param_t *q = &GL_INFO[id];
    v = clampf(v, q->min, q->max);
    if (q->names || q->step >= 1.0f) v = (float)(int)(v + 0.5f);
    e->p[id] = v;
}
float gl_get(const genloss_t *e, int id) { return id >= 0 && id < GL_COUNT ? e->p[id] : 0.0f; }
