/* GenLoss: Schwung audio FX adapter. Author: Filliformes. License: MIT.
 * Thin layer only: parameters, state and int16 audio. All the sound is in
 * ../engine/genloss.c.
 * No malloc, lock, file or log in process_block, set_param or get_param. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_fx_api_v2.h"
#include "../engine/genloss.h"
#include "../engine/presets.h"
#include "ui_tables.h"          /* generated: CHAIN_PARAMS, pages, knobs */

_Static_assert(UI_PARAM_COUNT == GL_COUNT, "GL_PARAMS changed: run scripts/gen_ui.py");

static const struct { const char *name; float v[GL_COUNT]; } PRESETS[] = {
#define X(name, ...) {name, {__VA_ARGS__}},
    GL_PRESETS(X)
#undef X
};
#define PRESET_COUNT ((int)(sizeof PRESETS / sizeof *PRESETS))

#define SAMPLE_RATE 44100.0f
#define BLOCK       128

typedef struct {
    genloss_t *e;
    int page;                   /* knob page shown, for the knob_N_* keys */
    uint32_t rng;               /* Randomize */
    int preset;                 /* the last one loaded: a label, the knobs may have moved since */
} inst_t;

/* ---------- lifecycle ---------- */
static void *create_instance(const char *module_dir, const char *config_json) {
    (void)module_dir; (void)config_json;
    inst_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->e = gl_create(SAMPLE_RATE);
    if (!s->e) { free(s); return NULL; }
    struct timespec now = {0, 0};
    clock_gettime(CLOCK_REALTIME, &now);
    s->rng = ((uint32_t)now.tv_nsec ^ (uint32_t)now.tv_sec * 2654435761u ^ (uint32_t)(uintptr_t)s) | 1u;
    gl_seed(s->e, s->rng);
    return s;
}

static void destroy_instance(void *instance) {
    inst_t *s = instance;
    if (!s) return;
    gl_destroy(s->e);
    free(s);
}

/* ---------- audio ---------- */
static inline int16_t to_i16(float x) {
    x *= 32768.0f;
    x = x > -32768.0f ? (x < 32767.0f ? x : 32767.0f) : -32768.0f;
    return (int16_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
}

static void process_block(void *instance, int16_t *io, int frames) {
    inst_t *s = instance;
    float l[BLOCK], r[BLOCK];
    if (!s || !io || frames <= 0) return;
    while (frames > 0) {
        int n = frames < BLOCK ? frames : BLOCK;
        for (int i = 0; i < n; i++) {
            l[i] = (float)io[2 * i] * (1.0f / 32768.0f);
            r[i] = (float)io[2 * i + 1] * (1.0f / 32768.0f);
        }
        gl_render(s->e, l, r, l, r, n);
        for (int i = 0; i < n; i++) {
            io[2 * i] = to_i16(l[i]);
            io[2 * i + 1] = to_i16(r[i]);
        }
        io += 2 * n;
        frames -= n;
    }
}

/* ---------- values ---------- */
static int find_key(const char *key) {
    for (int i = 0; i < GL_COUNT; i++)
        if (strcmp(key, GL_INFO[i].key) == 0) return i;
    return -1;
}

/* a plain decimal number and nothing else (no "nan" or "inf") */
static int parse_num(const char *val, float *out) {
    const char *p = val;
    while (*p == ' ') p++;
    if (*p == '-' || *p == '+') p++;
    if (*p == '.') p++;
    if (*p < '0' || *p > '9') return 0;
    char *end;
    float f = strtof(val, &end);
    while (*end == ' ') end++;
    if (*end || f < -1e6f || f > 1e6f) return 0;
    *out = f;
    return 1;
}

/* option i of "A|B|C": start and length, or NULL past the end */
static const char *option(const char *names, int i, int *len) {
    for (;;) {
        const char *bar = strchr(names, '|');
        if (i <= 0) {
            *len = bar ? (int)(bar - names) : (int)strlen(names);
            return i == 0 ? names : NULL;
        }
        if (!bar) return NULL;
        names = bar + 1;
        i--;
    }
}

/* option name first, then index; anything else changes nothing */
static void set_value(inst_t *s, int id, const char *val) {
    const gl_param_t *p = &GL_INFO[id];
    float f;
    if (p->names) {
        const char *o;
        int len;
        for (int i = 0; (o = option(p->names, i, &len)) != NULL; i++)
            if ((int)strlen(val) == len && memcmp(val, o, (size_t)len) == 0) {
                gl_set(s->e, id, (float)i);
                return;
            }
        if (!parse_num(val, &f) || f < 0.0f || f > p->max) return;
    } else {
        if (!parse_num(val, &f)) return;
        if (p->step >= 1.0f) f = (float)(int)(f < 0.0f ? f - 0.5f : f + 0.5f);
    }
    gl_set(s->e, id, f);                    /* the engine clamps and rounds enums */
}

/* A knob turn lands on the step grid, so that repeated steps reach exactly 0
 * (noise off, mix dry) and exactly the maximum (cutoff open). */
static void nudge(inst_t *s, int id, float detents) {
    const gl_param_t *p = &GL_INFO[id];
    float n = (gl_get(s->e, id) - p->min) / p->step + detents;
    float top = (p->max - p->min) / p->step;
    float v = n < 0.5f ? p->min
            : n > top - 0.5f ? p->max
            : p->min + p->step * (float)(int)(n + 0.5f);
    gl_set(s->e, id, v);
}

/* never hand back a truncated answer */
static int serve(char *buf, int buf_len, const char *str, int n) {
    if (n < 0 || n >= buf_len) return -1;
    memcpy(buf, str, (size_t)n);
    buf[n] = 0;
    return n;
}
static int serve_str(char *buf, int buf_len, const char *str) {
    return serve(buf, buf_len, str, (int)strlen(str));
}

/* the value as get_param and state give it */
static int get_value(const inst_t *s, int id, char *buf, int buf_len) {
    const gl_param_t *p = &GL_INFO[id];
    float f = gl_get(s->e, id);
    if (p->names) {
        int len;
        const char *o = option(p->names, (int)(f + 0.5f), &len);
        return o ? serve(buf, buf_len, o, len) : -1;
    }
    char tmp[32];
    if (p->step >= 1.0f) snprintf(tmp, sizeof tmp, "%d", (int)(f < 0.0f ? f - 0.5f : f + 0.5f));
    else                 snprintf(tmp, sizeof tmp, "%.3f", f);
    return serve_str(buf, buf_len, tmp);
}

/* the value as the knob overlay shows it, with its unit */
static int knob_text(const inst_t *s, int id, char *buf, int buf_len) {
    float f = gl_get(s->e, id);
    char tmp[32];
    if (GL_INFO[id].names) return get_value(s, id, buf, buf_len);
    switch (id) {
    case GL_AGE:     snprintf(tmp, sizeof tmp, "%.0f yr", f); break;
    case GL_NOISE:
        if (f <= 0.0f) return serve_str(buf, buf_len, "Off");
        snprintf(tmp, sizeof tmp, "%.0f dB", gl_noise_db(f));
        break;
    case GL_WOW_HZ:  snprintf(tmp, sizeof tmp, "%.2f Hz", f); break;
    case GL_FLUT_HZ: snprintf(tmp, sizeof tmp, "%.1f Hz", f); break;
    case GL_CUTOFF: {
        if (f >= 0.9995f) return serve_str(buf, buf_len, "Open");
        float hz = gl_cutoff_hz(f);
        if (hz < 999.5f) snprintf(tmp, sizeof tmp, "%.0f Hz", hz);
        else             snprintf(tmp, sizeof tmp, "%.1f kHz", hz * 0.001f);
        break;
    }
    case GL_SHAPE: {                                /* LP at 0, BP half way, HP at 1 */
        int pc = (int)(f * 100.0f + 0.5f);
        if (pc <= 0)        return serve_str(buf, buf_len, "LP");
        if (pc == 50)       return serve_str(buf, buf_len, "BP");
        if (pc >= 100)      return serve_str(buf, buf_len, "HP");
        if (pc < 50) snprintf(tmp, sizeof tmp, "LP>BP %d%%", pc * 2);
        else         snprintf(tmp, sizeof tmp, "BP>HP %d%%", (pc - 50) * 2);
        break;
    }
    case GL_SPREAD:
        if (f <= 0.0f) return serve_str(buf, buf_len, "Mono");
        snprintf(tmp, sizeof tmp, "%.0f%%", f * 100.0f);
        break;
    case GL_CLASSIC:
        if (f <= 0.0f) return serve_str(buf, buf_len, "Off");
        snprintf(tmp, sizeof tmp, "%.1f kHz", gl_rate_hz(f) * 0.001f);
        break;
    case GL_LEVEL:   snprintf(tmp, sizeof tmp, "%+.1f dB", f); break;
    case GL_ATTACK:  snprintf(tmp, sizeof tmp, "%.1f ms", gl_attack_ms(f)); break;
    case GL_RELEASE: snprintf(tmp, sizeof tmp, "%.0f ms", gl_release_ms(f)); break;
    default:         snprintf(tmp, sizeof tmp, "%.0f%%", f * 100.0f); break;
    }
    return serve_str(buf, buf_len, tmp);
}

/* ---------- presets ---------- */
static int find_preset(const char *val) {           /* name or index; -1 = neither */
    float f;
    for (int i = 0; i < PRESET_COUNT; i++)
        if (strcmp(val, PRESETS[i].name) == 0) return i;
    if (!parse_num(val, &f) || f < 0.0f || f > (float)(PRESET_COUNT - 1)) return -1;
    return (int)(f + 0.5f);
}

static void load_preset(inst_t *s, int i) {
    if (i < 0) return;
    s->preset = i;
    for (int id = 0; id < GL_COUNT; id++) gl_set(s->e, id, PRESETS[i].v[id]);
}

/* the preset that is exactly the present sound, or the first */
static int match_preset(const inst_t *s) {
    for (int i = 0; i < PRESET_COUNT; i++) {
        int same = 1;
        for (int id = 0; id < GL_COUNT && same; id++) {
            float d = gl_get(s->e, id) - PRESETS[i].v[id];
            same = d < 0.0006f && d > -0.0006f;     /* state keeps 3 decimals */
        }
        if (same) return i;
    }
    return 0;
}

/* ---------- state ---------- */
/* value of "key" in a JSON object, quoted or bare; tolerant of white space */
static int state_get(const char *json, const char *key, char *out, int n) {
    char q[40];
    int ql = snprintf(q, sizeof q, "\"%s\"", key);
    for (const char *p = strstr(json, q); p; p = strstr(p, q)) {
        p += ql;
        const char *v = p;
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        if (*v++ != ':') continue;                  /* matched a value, not a key */
        while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
        int quoted = *v == '"', i = 0;
        if (quoted) v++;
        while (*v && i < n - 1 &&
               (quoted ? *v != '"' : !strchr(",} \t\r\n", *v))) out[i++] = *v++;
        out[i] = 0;
        return i > 0;
    }
    return 0;
}

static void set_state(inst_t *s, const char *json) {
    char v[32];
    for (int id = 0; id < GL_COUNT; id++)
        if (state_get(json, GL_INFO[id].key, v, sizeof v))
            set_value(s, id, v);
        else if ((id == GL_DROPS || id == GL_SNAGS) && state_get(json, "age", v, sizeof v))
            gl_set(s->e, id, 1.0f);     /* saved before these two existed: old tape always failed then */
    /* before 0.3.0 Spread started where the sound is stereo, which is now 25 % */
    if (state_get(json, "spread", v, sizeof v) && !state_get(json, "format", v, sizeof v))
        gl_set(s->e, GL_SPREAD, 0.25f + 0.75f * gl_get(s->e, GL_SPREAD));
    /* only the label: loading it here would undo the knobs turned since */
    int i = state_get(json, "preset", v, sizeof v) ? find_preset(v) : -1;
    s->preset = i >= 0 ? i : match_preset(s);
}

static int get_state(const inst_t *s, char *buf, int buf_len) {
    int n = 0;
    for (int id = 0; id < GL_COUNT; id++) {
        char v[32];
        if (get_value(s, id, v, sizeof v) < 0) continue;
        int w = snprintf(buf + n, (size_t)(buf_len - n), "%c\"%s\":\"%s\"",
                         n ? ',' : '{', GL_INFO[id].key, v);
        if (w < 0 || w >= buf_len - n) return -1;
        n += w;
    }
    int w = snprintf(buf + n, (size_t)(buf_len - n), ",\"preset\":\"%s\",\"format\":\"2\"}", PRESETS[s->preset].name);
    return w < 0 || w >= buf_len - n ? -1 : n + w;
}

/* ---------- randomize ---------- */
#define RANDOMIZE_OFF "-"
#define RANDOMIZE_GO  "Go!"

static float rnd(inst_t *s, float lo, float hi) {
    uint32_t x = s->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s->rng = x;
    return lo + (hi - lo) * (float)(x >> 8) * (1.0f / 16777216.0f);
}
static int chance(inst_t *s, float p) { return rnd(s, 0.0f, 1.0f) < p; }
static void roll(inst_t *s, int id, float lo, float hi) {       /* on the knob's own steps */
    const gl_param_t *p = &GL_INFO[id];
    gl_set(s->e, id, p->min + p->step * (float)(int)((rnd(s, lo, hi) - p->min) / p->step + 0.5f));
}
static void maybe(inst_t *s, int id, float p, float lo, float hi) {     /* else off */
    if (chance(s, p)) roll(s, id, lo, hi); else gl_set(s->e, id, 0.0f);
}

/* A new sound that can be played: a bit of everything, extremes rare. Left alone, on purpose: Mix, Comp Level, Noise Gate,
 * Drops, Snags. */
static void randomize(inst_t *s) {
    genloss_t *e = s->e;
    float u = rnd(s, 0.0f, 1.0f);
    if (chance(s, 0.12f)) roll(s, GL_AGE, 40.0f, 60.0f); else roll(s, GL_AGE, 2.0f, 36.0f);
    maybe(s, GL_NOISE, 0.75f, 0.05f, 0.45f);                                    /* -87 to -62 dBFS */
    maybe(s, GL_CRACKLE, 0.35f, 0.10f, 0.50f);
    roll(s, GL_WOW, 0.55f * u * u, 0.55f * u * u);
    if (chance(s, 0.75f)) roll(s, GL_WOW_HZ, 0.25f, 1.0f); else roll(s, GL_WOW_HZ, 1.0f, 2.5f);
    u = rnd(s, 0.0f, 1.0f);
    roll(s, GL_FLUTTER, 0.50f * u * u, 0.50f * u * u);
    roll(s, GL_FLUT_HZ, 5.0f, 12.0f);

    u = rnd(s, 0.0f, 3.0f);
    gl_set(e, GL_GAIN_TYPE, u < 1.0f ? 0.0f : u < 2.0f ? 1.0f : 2.0f);
    maybe(s, GL_GAIN, 0.65f, 0.10f, 0.70f);
    u = rnd(s, 0.0f, 1.0f);
    if (u < 0.45f)      { gl_set(e, GL_SHAPE, 0.0f); gl_set(e, GL_CUTOFF, 1.0f); }      /* no filter */
    else if (u < 0.70f) { gl_set(e, GL_SHAPE, 0.0f); roll(s, GL_CUTOFF, 0.55f, 0.90f); }        /* low-pass, 1.2 to 11 kHz */
    else if (u < 0.90f) { roll(s, GL_SHAPE, 0.20f, 0.38f); roll(s, GL_CUTOFF, 0.50f, 0.70f); }  /* towards band-pass, 0.9 to 3 kHz; all the way there a beat nearly vanishes */
    else                { roll(s, GL_SHAPE, 0.90f, 1.0f); roll(s, GL_CUTOFF, 0.15f, 0.30f); }   /* high-pass, 100 to 260 Hz */
    maybe(s, GL_SUSTAIN, 0.65f, 0.25f, 0.90f);
    roll(s, GL_ATTACK, 0.20f, 0.85f);
    roll(s, GL_RELEASE, 0.15f, 0.75f);

    if (chance(s, 0.5f)) roll(s, GL_SPREAD, 0.40f, 1.0f); else gl_set(e, GL_SPREAD, 0.25f);     /* never mono by surprise */
    gl_set(e, GL_DRY, chance(s, 0.25f) ? 1.0f : 0.0f);
    maybe(s, GL_CLASSIC, 0.25f, 0.10f, 0.65f);                                  /* 18 to 4 kHz */
}

/* ---------- parameters ---------- */
/* "knob_3_value": returns 2 (the knob, 0-based) and leaves "value" in *what */
static int parse_knob(const char *key, const char **what) {
    if (strncmp(key, "knob_", 5) != 0) return -1;
    if (key[5] < '1' || key[5] > '8' || key[6] != '_') return -1;
    *what = key + 7;
    return key[5] - '1';
}

static void set_param(void *instance, const char *key, const char *val) {
    inst_t *s = instance;
    if (!s || !key || !val) return;
    if (strcmp(key, "state") == 0) { set_state(s, val); return; }
    if (strcmp(key, "_level") == 0) {               /* page shown, by level key or name */
        s->page = 0;
        for (int i = 1; i < UI_PAGES; i++)
            if (strcmp(val, UI_PAGE_KEY[i]) == 0 || strcmp(val, UI_PAGE_NAME[i]) == 0) s->page = i;
        return;
    }
    const char *what;
    int knob = parse_knob(key, &what);
    if (knob >= 0) {
        int id = UI_KNOBS[s->page][knob];
        float d;
        if (id < 0 || strcmp(what, "adjust") != 0 || !parse_num(val, &d)) return;
        if (id == GL_BUTTON) { if (d != 0.0f) randomize(s); }
        else if (id == GL_PRESET) {
            float to = (float)s->preset + d;        /* at either end: no reload */
            int i = to < 0.5f ? 0 : to > (float)PRESET_COUNT - 1.5f ? PRESET_COUNT - 1 : (int)(to + 0.5f);
            if (i != s->preset) load_preset(s, i);
        }
        else nudge(s, id, d);
        return;
    }
    if (strcmp(key, "randomize") == 0) {            /* the name or the index of the second option, nothing else */
        if (strcmp(val, RANDOMIZE_GO) == 0 || strcmp(val, "1") == 0) randomize(s);
        return;
    }
    if (strcmp(key, "preset") == 0) { load_preset(s, find_preset(val)); return; }
    int id = find_key(key);
    if (id >= 0) set_value(s, id, val);
}

static int get_param(void *instance, const char *key, char *buf, int buf_len) {
    inst_t *s = instance;
    if (!s || !key || !buf || buf_len < 1) return -1;

    const char *what;
    int knob = parse_knob(key, &what);
    if (knob >= 0) {
        int id = UI_KNOBS[s->page][knob];
        if (id < 0) return -1;
        if (id == GL_BUTTON) return strcmp(what, "name") == 0 ? serve_str(buf, buf_len, "Randomize")
                                  : strcmp(what, "value") == 0 ? serve_str(buf, buf_len, RANDOMIZE_OFF) : -1;
        if (id == GL_PRESET) return strcmp(what, "name") == 0 ? serve_str(buf, buf_len, "Preset")
                                  : strcmp(what, "value") == 0 ? serve_str(buf, buf_len, PRESETS[s->preset].name) : -1;
        if (strcmp(what, "name") == 0)  return serve_str(buf, buf_len, GL_INFO[id].label);
        if (strcmp(what, "value") == 0) return knob_text(s, id, buf, buf_len);
        return -1;
    }
    if (strcmp(key, "chain_params") == 0) return serve_str(buf, buf_len, CHAIN_PARAMS);
    if (strcmp(key, "name") == 0)         return serve_str(buf, buf_len, "GenLoss");
    if (strcmp(key, "state") == 0)        return get_state(s, buf, buf_len);
    if (strcmp(key, "randomize") == 0)    return serve_str(buf, buf_len, RANDOMIZE_OFF);
    if (strcmp(key, "preset") == 0)       return serve_str(buf, buf_len, PRESETS[s->preset].name);

    int id = find_key(key);
    /* unknown keys must answer -1 (0 breaks Master FX editing) */
    return id >= 0 ? get_value(s, id, buf, buf_len) : -1;
}

/* ---------- export ---------- */
audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host) {
    static audio_fx_api_v2_t api = {
        .api_version      = AUDIO_FX_API_VERSION_2,
        .create_instance  = create_instance,
        .destroy_instance = destroy_instance,
        .process_block    = process_block,
        .set_param        = set_param,
        .get_param        = get_param,
        .on_midi          = NULL,
    };
    (void)host;
    return &api;
}
