/* Adapter contract test. It includes the adapter so it can walk its tables.
 *   gcc -O1 -fsanitize=address,undefined tests/adapter.c src/engine/genloss.c -lm
 *   ./a.out <dump_dir> && python3 -I tests/check_ui.py <dump_dir> */
#include <math.h>
#include "../src/dsp/genloss.c"

static audio_fx_api_v2_t *api;
static int fails, checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const char *get(void *in, const char *key) {
    static char bufs[4][16384];
    static int k;
    char *buf = bufs[k = (k + 1) & 3];
    int n = api->get_param(in, key, buf, sizeof bufs[0]);
    if (n < 0) return "<-1>";
    CHECK(n == (int)strlen(buf), "%s: length %d != strlen", key, n);
    return buf;
}
#define IS(in, key, want) CHECK(strcmp(get(in, key), want) == 0, "%s = %s, want %s", key, get(in, key), want)

static void test_params(void *in) {
    for (int id = 0; id < GL_COUNT; id++) {
        const gl_param_t *p = &GL_INFO[id];
        char v[64], keep[64];
        if (p->names) {
            const char *o;
            int len, n = 0;
            for (int i = 0; (o = option(p->names, i, &len)) != NULL; i++, n++) {
                char name[32];
                snprintf(name, sizeof name, "%.*s", len, o);
                api->set_param(in, p->key, name);
                IS(in, p->key, name);
                api->set_param(in, p->key, "0");
                snprintf(v, sizeof v, "%d", i);
                api->set_param(in, p->key, v);
                IS(in, p->key, name);
            }
            CHECK(n == (int)p->max + 1, "%s: %d names, max %g", p->key, n, p->max);
        } else {
            const float pts[5] = {p->min, p->max, 0.5f * (p->min + p->max), p->min - 5000, p->max + 5000};
            for (int i = 0; i < 5; i++) {
                float want = pts[i] < p->min ? p->min : pts[i] > p->max ? p->max : pts[i];
                snprintf(v, sizeof v, "%.4f", pts[i]);
                api->set_param(in, p->key, v);
                CHECK(fabsf((float)atof(get(in, p->key)) - want) <= (p->step >= 1 ? 0.5f : 0.001f),
                      "%s: set %s got %s", p->key, v, get(in, p->key));
            }
        }
        strcpy(keep, get(in, p->key));
        static const char *const JUNK[] = {"", " ", "nan", "inf", "-inf", "bogus", "1x", "--1", "1e999", "-", "."};
        for (size_t j = 0; j < sizeof JUNK / sizeof *JUNK; j++) {
            api->set_param(in, p->key, JUNK[j]);
            IS(in, p->key, keep);
        }
        if (p->names) {
            api->set_param(in, p->key, "99");
            api->set_param(in, p->key, "-1");
            IS(in, p->key, keep);
        }
    }
    IS(in, "nope", "<-1>");
    IS(in, "ui_hierarchy", "<-1>");
    IS(in, "name", "GenLoss");
    IS(in, "mix:base", "<-1>");
    IS(in, "foo:base", "<-1>");
    api->set_param(in, "nope", "1");
    api->set_param(NULL, "mix", "1");
    api->set_param(in, NULL, "1");
    api->set_param(in, "mix", NULL);
}

static void test_state(void) {
    void *a = api->create_instance(".", NULL), *b = api->create_instance(".", NULL);
    for (int id = 0; id < GL_COUNT; id++) {
        const gl_param_t *p = &GL_INFO[id];
        char v[64];
        float x = p->names ? p->max : p->min + 0.3f * (p->max - p->min);
        if (p->names && p->def == p->max) x = p->min;
        snprintf(v, sizeof v, "%.3f", x);
        api->set_param(a, p->key, v);
        CHECK(gl_get(((inst_t *)a)->e, id) != p->def, "%s left at its default", p->key);
    }
    static char st[4096], st2[4096], pretty[8192];
    int n = api->get_param(a, "state", st, sizeof st);
    CHECK(n > 0 && n == (int)strlen(st) && st[0] == '{' && st[n - 1] == '}', "state %d %s", n, st);
    api->set_param(b, "state", st);
    for (int id = 0; id < GL_COUNT; id++) IS(b, GL_INFO[id].key, get(a, GL_INFO[id].key));
    api->get_param(b, "state", st2, sizeof st2);
    CHECK(strcmp(st, st2) == 0, "state differs: %s / %s", st, st2);

    /* as the host saves it again: spaces and new lines */
    int w = 0;
    for (int i = 0; i < n; i++) {
        pretty[w++] = st[i];
        if (st[i] == ',' || st[i] == '{') { pretty[w++] = '\n'; pretty[w++] = ' '; }
        if (st[i] == ':') pretty[w++] = ' ';
    }
    pretty[w] = 0;
    void *c = api->create_instance(".", NULL);
    api->set_param(c, "state", pretty);
    api->get_param(c, "state", st2, sizeof st2);
    CHECK(strcmp(st, st2) == 0, "pretty state differs");
    api->set_param(c, "state", "{\"mix\":0.25,\"gain_type\":1}");
    IS(c, "mix", "0.250"); IS(c, "gain_type", "Overdrive");
    static const char *const BAD[] = {"", "{", "{\"mix\"", "{\"mix\":", "{\"mix\":\"", "mix", "{\"mix\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}"};
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) api->set_param(c, "state", BAD[i]);
    IS(c, "mix", "0.250");
    api->destroy_instance(a); api->destroy_instance(b); api->destroy_instance(c);
}

/* every answer in every buffer size: exact heap buffers so ASan sees an overrun */
static void test_tiny(void *in) {
    static const char *const EXTRA[] = {"state", "chain_params", "name", "knob_1_name", "knob_1_value", "knob_3_value", "randomize", "preset"};
    static char full[16384];
    for (int k = 0; k < GL_COUNT + 8; k++) {
        const char *key = k < GL_COUNT ? GL_INFO[k].key : EXTRA[k - GL_COUNT];
        int n = api->get_param(in, key, full, sizeof full);
        CHECK(n > 0, "%s: %d", key, n);
        for (int len = 0; len <= n + 2; len++) {
            char *buf = malloc(len ? len : 1);
            int r = api->get_param(in, key, buf, len);
            CHECK(len > n ? r == n : r == -1, "%s len %d returned %d", key, len, r);
            free(buf);
        }
    }
}

static void text(void *in, const char *key, const char *val, int knob, const char *want) {
    char k[32];
    api->set_param(in, key, val);
    snprintf(k, sizeof k, "knob_%d_value", knob);
    IS(in, k, want);
}

static void test_knobs(void) {
    void *in = api->create_instance(".", NULL);
    CHECK(UI_PAGES == 3, "%d pages", UI_PAGES);
    for (int page = 0; page < UI_PAGES; page++) {
        api->set_param(in, "_level", page & 1 ? UI_PAGE_NAME[page] : UI_PAGE_KEY[page]);
        for (int k = 0; k < 8; k++) {
            char name[32], value[32], adjust[32];
            snprintf(name, sizeof name, "knob_%d_name", k + 1);
            snprintf(value, sizeof value, "knob_%d_value", k + 1);
            snprintf(adjust, sizeof adjust, "knob_%d_adjust", k + 1);
            int id = UI_KNOBS[page][k];
            CHECK(id == (page < 2 || k < 6 ? 8 * page + k : k == 6 ? GL_PRESET : GL_BUTTON), "page %d knob %d is %d", page, k, id);
            if (id < 0) { IS(in, name, "<-1>"); IS(in, value, "<-1>"); api->set_param(in, adjust, "+1"); continue; }
            if (id == GL_BUTTON) { IS(in, name, "Randomize"); IS(in, value, "-"); continue; }
            if (id == GL_PRESET) { IS(in, name, "Preset"); IS(in, value, PRESETS[0].name); continue; }
            IS(in, name, GL_INFO[id].label);
            for (int i = 0; i < 400; i++) api->set_param(in, adjust, "-1");
            CHECK(gl_get(((inst_t *)in)->e, id) == GL_INFO[id].min, "%s not at min", GL_INFO[id].key);
            api->set_param(in, adjust, "+1");
            CHECK(fabsf(gl_get(((inst_t *)in)->e, id) - GL_INFO[id].min - GL_INFO[id].step) < 1e-4f, "%s step", GL_INFO[id].key);
            api->set_param(in, adjust, "junk");
            api->set_param(in, adjust, "1000000");
            CHECK(gl_get(((inst_t *)in)->e, id) == GL_INFO[id].max, "%s not at max", GL_INFO[id].key);
            CHECK(get(in, value)[0] != '<', "%s: no value", GL_INFO[id].key);
        }
    }
    static const char *const ODD[] = {"knob_", "knob_0_name", "knob_9_value", "knob_1", "knob_10_name", "knob_1_min"};
    for (size_t i = 0; i < sizeof ODD / sizeof *ODD; i++) { IS(in, ODD[i], "<-1>"); api->set_param(in, ODD[i], "1"); }

    /* every step down from the default lands on exactly 0: the hiss is really off */
    api->set_param(in, "_level", "root");
    api->set_param(in, "noise", "0.15");
    for (int i = 0; i < 15; i++) api->set_param(in, "knob_3_adjust", "-1");
    CHECK(gl_get(((inst_t *)in)->e, GL_NOISE) == 0.0f, "noise %g", gl_get(((inst_t *)in)->e, GL_NOISE));
    IS(in, "knob_3_value", "Off");

    char want[32];
    text(in, "mix", "0.5", 1, "50%");
    text(in, "age", "12", 2, "12 yr");
    snprintf(want, sizeof want, "%.0f dB", gl_noise_db(0.5f));
    text(in, "noise", "0.5", 3, want);
    text(in, "wow_rate", "0.5", 6, "0.50 Hz");
    text(in, "flut_rate", "7", 8, "7.0 Hz");
    api->set_param(in, "_level", "settings");
    text(in, "noise_gate", "Off", 1, "Off");
    text(in, "spread", "0.4", 2, "40%");
    text(in, "spread", "0", 2, "Mono");
    text(in, "drops", "Off", 3, "Off");
    text(in, "snags", "Off", 4, "Off");
    text(in, "dry_type", "Chorus", 5, "Chorus");
    text(in, "classic", "0", 6, "Off");
    text(in, "classic", "0.5", 6, "6.0 kHz");
    text(in, "classic", "1", 6, "1.5 kHz");
    api->set_param(in, "_level", "drive");
    text(in, "gain_type", "Overdrive", 1, "Overdrive");
    text(in, "filter", "0", 3, "LP");
    text(in, "filter", "0.15", 3, "LP>BP 30%");
    text(in, "filter", "0.5", 3, "BP");
    text(in, "filter", "0.7", 3, "BP>HP 40%");
    text(in, "filter", "1", 3, "HP");
    text(in, "cutoff", "1", 4, "Open");
    float hz = gl_cutoff_hz(0.2f);
    snprintf(want, sizeof want, hz < 999.5f ? "%.0f Hz" : "%.1f kHz", hz < 999.5f ? hz : hz / 1000);
    text(in, "cutoff", "0.2", 4, want);
    hz = gl_cutoff_hz(0.9f);
    snprintf(want, sizeof want, "%.1f kHz", hz / 1000);
    text(in, "cutoff", "0.9", 4, want);
    text(in, "comp_level", "-3.5", 5, "-3.5 dB");
    text(in, "comp_level", "3", 5, "+3.0 dB");
    snprintf(want, sizeof want, "%.1f ms", gl_attack_ms(0.63f));
    text(in, "attack", "0.63", 6, want);
    snprintf(want, sizeof want, "%.0f ms", gl_release_ms(0.5f));
    text(in, "release", "0.5", 7, want);
    text(in, "sustain", "0.75", 8, "75%");
    api->destroy_instance(in);
}

static void test_audio(void) {
    enum { N = 44100, SKIP = 22050 };
    static int16_t io[2 * N], src[2 * N];
    void *in = api->create_instance(".", NULL);
    CHECK(api->on_midi == NULL, "on_midi");
    for (int i = 0; i < 2 * N; i++) src[i] = (int16_t)(8000.0 * sin(i * 0.031));

    /* Mix 0 with the default filter: the input, sample for sample, once settled; whatever else is set */
    for (int loud = 0; loud < 2; loud++) {
        for (int id = 0; id < GL_COUNT; id++)
            if (loud && id != GL_SHAPE && id != GL_CUTOFF && id != GL_DRY)   /* Chorus: Mix 0 is still tape */
                gl_set(((inst_t *)in)->e, id, GL_INFO[id].max);
        api->set_param(in, "mix", "0");
        memcpy(io, src, sizeof io);
        api->process_block(in, io, N);              /* larger than one chunk */
        int worst = 0;
        for (int i = 2 * SKIP; i < 2 * N; i++) worst = abs(io[i] - src[i]) > worst ? abs(io[i] - src[i]) : worst;
        CHECK(worst == 0, "mix 0 (%s) differs by %d", loud ? "all up" : "default", worst);
    }

    /* full scale and every extreme, odd block sizes: no crash */
    for (int i = 0; i < 2 * N; i++) io[i] = (i & 64) ? 32767 : -32768;
    for (int id = 0; id < GL_COUNT; id++) gl_set(((inst_t *)in)->e, id, GL_INFO[id].max);
    api->process_block(in, io, N);
    api->process_block(in, io, 1);
    api->process_block(in, io, 129);
    api->process_block(in, io, 0);
    api->process_block(in, io, -5);
    api->process_block(in, NULL, 128);
    api->process_block(NULL, io, 128);
    api->destroy_instance(in);
    api->destroy_instance(NULL);
}

static void test_randomize(void) {
    enum { N = 128 * 200 };                         /* 0.58 s of a beat per roll */
    static int16_t src[2 * N], io[2 * N];
    void *in = api->create_instance(".", NULL);
    genloss_t *e = ((inst_t *)in)->e;
    static const struct { const char *key, *val; } KEEP[] = {{"mix", "0.700"}, {"comp_level", "-3.000"}, {"noise_gate", "Off"}, {"drops", "Off"}, {"snags", "Off"}};
    double ref = 0, lo = 99, hi = -99, sum = 0;
    int off = 0, wow = 0, old = 0, moved[GL_COUNT] = {0};
    float first[GL_COUNT];
    ((inst_t *)in)->rng = 12345;
    for (int i = 0; i < N; i++) {
        double t = (i % 22050) / 44100.0, x = 9000 * exp(-12 * t) * sin(6.2832 * (50 * t + 2 * (1 - exp(-35 * t)))) + 1500 * sin(i * 0.031) + 1200 * sin(i * 0.047) + 700 * sin(i * 0.21);
        src[2 * i] = src[2 * i + 1] = (int16_t)x; ref += x * x;
    }
    for (int k = 0; k < 5; k++) api->set_param(in, KEEP[k].key, KEEP[k].val);
    char before[4096]; strcpy(before, get(in, "state"));
    static const char *const NOT[] = {"-", "0", "", "2", "junk"};
    for (int k = 0; k < 5; k++) { api->set_param(in, "randomize", NOT[k]); IS(in, "state", before); }
    api->set_param(in, "state", "{\"randomize\":\"Go!\"}"); IS(in, "state", before);
    api->set_param(in, "_level", "settings");
    for (int id = 0; id < GL_COUNT; id++) first[id] = gl_get(e, id);
    for (int r = 0; r < 200; r++) {
        if (r % 3 == 0) api->set_param(in, "randomize", "Go!"); else api->set_param(in, r % 3 == 1 ? "randomize" : "knob_8_adjust", "1");
        IS(in, "randomize", "-");
        for (int k = 0; k < 5; k++) IS(in, KEEP[k].key, KEEP[k].val);
        for (int id = 0; id < GL_COUNT; id++) {
            float v = gl_get(e, id), n = (v - GL_INFO[id].min) / GL_INFO[id].step;
            CHECK(fabsf(n - roundf(n)) < 1e-2f, "%s off its steps: %g", GL_INFO[id].key, v);
            if (v != first[id]) moved[id]++;
        }
        wow += gl_get(e, GL_WOW) > 0.5f; old += gl_get(e, GL_AGE) >= 40;
        memcpy(io, src, sizeof io); gl_reset(e);
        api->process_block(in, io, N);
        double s = 0; for (int i = N; i < 2 * N; i++) s += (double)io[i] * io[i];
        s = 10 * log10(s / ref + 1e-12); sum += s; if (s < lo) lo = s; if (s > hi) hi = s; off += s < -10;
    }
    for (int id = 0; id < GL_COUNT; id++) {
        int kept = id == GL_MIX || id == GL_LEVEL || id == GL_GATE || id == GL_DROPS || id == GL_SNAGS;
        CHECK(kept ? moved[id] == 0 : moved[id] > 20, "%s changed %d times in 200", GL_INFO[id].key, moved[id]);
    }
    printf("randomize: 200 rolls, loudness against the input (Comp Level -3, Mix 70%%): mean %.1f, lowest %.1f, highest %.1f dB; %d with old tape, %d below -10 dB, %d with strong wow\n", sum / 200, lo, hi, old, off, wow);
    CHECK(lo > -18 && hi < 6 && off < 20, "a roll is nearly silent or far too loud");
    api->destroy_instance(in);
}

static void test_presets(void) {
    enum { N = 128 * 690 };                         /* 2 s of a beat with chords */
    static int16_t src[2 * N], io[2 * N];
    void *in = api->create_instance(".", NULL), *b = api->create_instance(".", NULL);
    genloss_t *e = ((inst_t *)in)->e;
    char fresh[4096], st[4096], st2[4096];
    CHECK(PRESET_COUNT == 13, "%d presets", PRESET_COUNT);
    IS(in, "preset", "Default");
    strcpy(fresh, get(in, "state"));

    /* 1 = the defaults; 3 and 4 = the states read off the Move they were made on, without a preset name: they find it by themselves.
     * (Wide Drift had Drops and Snags on there; at 14 years they do nothing.) */
    api->set_param(in, "age", "50"); api->set_param(in, "preset", "Default");
    IS(in, "state", fresh);
    static const char *const HIS[2] = {
        "{\"mix\": \"1.000\", \"age\": \"14\", \"noise\": \"0.130\", \"crackle\": \"0.400\", \"wow\": \"0.460\", \"wow_rate\": \"0.400\", \"flutter\": \"0.020\", \"flut_rate\": \"11.000\", \"gain_type\": \"Overdrive\", \"gain\": \"0.000\", \"filter\": \"0.000\", \"cutoff\": \"0.730\", \"comp_level\": \"0.120\", \"attack\": \"0.390\", \"release\": \"0.560\", \"sustain\": \"0.000\", \"noise_gate\": \"On\", \"spread\": \"0.960\", \"drops\": \"Off\", \"snags\": \"Off\", \"dry_type\": \"Clean\", \"classic\": \"0.000\"}",
        "{\"mix\": \"1.000\", \"age\": \"12\", \"noise\": \"0.805\", \"crackle\": \"0.540\", \"wow\": \"0.000\", \"wow_rate\": \"3.000\", \"flutter\": \"0.000\", \"flut_rate\": \"4.000\", \"gain_type\": \"Boost\", \"gain\": \"0.330\", \"filter\": \"0.250\", \"cutoff\": \"0.775\", \"comp_level\": \"0.660\", \"attack\": \"0.980\", \"release\": \"0.925\", \"sustain\": \"0.290\", \"noise_gate\": \"Off\", \"spread\": \"1.000\", \"drops\": \"Off\", \"snags\": \"Off\", \"dry_type\": \"Clean\", \"classic\": \"0.000\"}"};
    for (int k = 0; k < 2; k++) {
        api->set_param(b, "state", HIS[k]);
        IS(b, "preset", k ? "Ambient Noise" : "Wide Drift");
        api->set_param(in, "preset", k ? "3" : "2");
        IS(in, "state", get(b, "state"));
    }
    IS(in, "drops", "Off");
    api->set_param(in, "state", "{\"mix\":\"1\",\"age\":\"58\"}"); IS(in, "drops", "On"); IS(in, "snags", "On");    /* a set from before the switches */
    api->set_param(in, "state", "{\"mix\":\"0.5\"}"); IS(in, "drops", "On");
    api->set_param(in, "preset", "Wide Drift");

    /* a set saved after a preset was changed by hand comes back as it was */
    api->set_param(in, "age", "33"); api->set_param(in, "mix", "0.4");
    strcpy(st, get(in, "state"));
    api->set_param(b, "preset", "Radio"); api->set_param(b, "state", st);
    IS(b, "state", st); IS(b, "preset", "Wide Drift"); IS(b, "age", "33");
    api->set_param(in, "state", "{\"preset\":\"Gone\",\"age\":\"7\"}"); IS(in, "age", "7");      /* unknown name: values still land */

    /* Spread from before 0.3.0 is moved to where it sounds the same, once */
    api->set_param(b, "state", "{\"age\":\"12\",\"spread\":\"0.000\"}"); IS(b, "spread", "0.250");
    api->set_param(b, "state", "{\"age\":\"12\",\"spread\":\"1.000\"}"); IS(b, "spread", "1.000");
    api->set_param(b, "spread", "0"); strcpy(st2, get(b, "state")); api->set_param(b, "state", st2); IS(b, "spread", "0.000");

    /* junk changes nothing; the knob walks the list and stops at its ends */
    strcpy(st, get(in, "state"));
    static const char *const NOT[] = {"", "-1", "13", "nan", "junk", "radio"};
    for (int k = 0; k < 6; k++) { api->set_param(in, "preset", NOT[k]); IS(in, "state", st); }
    api->set_param(in, "_level", "settings"); api->set_param(in, "preset", "0");
    for (int i = 1; i < 15; i++) {
        if (i == 13) { api->set_param(in, "age", "1"); strcpy(st, get(in, "state")); }
        api->set_param(in, "knob_7_adjust", "1");
        IS(in, "knob_7_value", PRESETS[i < 13 ? i : 12].name);
        if (i >= 13) IS(in, "state", st);
    }
    api->set_param(in, "knob_7_adjust", "-1000000"); IS(in, "state", fresh);

    double ref = 0; int16_t top = 0;
    for (int i = 0; i < N; i++) {
        double t = (i % 22050) / 44100.0, x = 9000 * exp(-12 * t) * sin(6.2832 * (50 * t + 2 * (1 - exp(-35 * t)))) + 1500 * sin(i * 0.031) + 1200 * sin(i * 0.047) + 700 * sin(i * 0.21);
        src[2 * i] = src[2 * i + 1] = (int16_t)x; if (i >= N / 4) ref += 2 * x * x;
    }
    for (int k = 0; k < PRESET_COUNT; k++) {
        CHECK(strlen(PRESETS[k].name) <= 14, "%s: too long", PRESETS[k].name);
        for (int j = 0; j < k; j++) CHECK(strcmp(PRESETS[k].name, PRESETS[j].name) != 0, "%s twice", PRESETS[k].name);
        api->set_param(in, "preset", PRESETS[k].name);
        IS(in, "preset", PRESETS[k].name);
        for (int id = 0; id < GL_COUNT; id++) {
            float v = PRESETS[k].v[id], n = (v - GL_INFO[id].min) / GL_INFO[id].step;
            CHECK(gl_get(e, id) == v, "%s: %s is %g, not %g", PRESETS[k].name, GL_INFO[id].key, gl_get(e, id), v);
            CHECK(k == 2 || k == 3 || fabsf(n - roundf(n)) < 1e-2f, "%s: %s off its steps", PRESETS[k].name, GL_INFO[id].key);
        }
        strcpy(st, get(in, "state")); api->set_param(b, "state", st); strcpy(st2, get(b, "state"));
        CHECK(strcmp(st, st2) == 0, "%s: state differs", PRESETS[k].name);
        memcpy(io, src, sizeof io); gl_reset(e); api->process_block(in, io, N);
        double s = 0, sl = 0, sr = 0, lr = 0; top = 0;
        for (int i = N / 4; i < N; i++) { double l = io[2 * i], r = io[2 * i + 1]; sl += l * l; sr += r * r; lr += l * r; if (abs(io[2 * i]) > top) top = (int16_t)abs(io[2 * i]); }
        s = 10 * log10((sl + sr) / ref + 1e-12);
        printf("preset %2d %-12s %+5.1f dB against the input, peak %5.1f dBFS, left/right likeness %.2f\n", k + 1, PRESETS[k].name, s, 20 * log10(top / 32768.0 + 1e-9), lr / sqrt(sl * sr + 1e-9));
        CHECK(s > -7 && s < 4 && top < 32767, "%s: level %.1f dB, peak %d", PRESETS[k].name, s, top);
    }
    api->destroy_instance(in); api->destroy_instance(b);
}

int main(int argc, char **argv) {
    static host_api_v1_t host;
    api = move_audio_fx_init_v2(&host);
    CHECK(api && api->api_version == 2, "api");
    void *in = api->create_instance(".", NULL);
    test_params(in);
    test_tiny(in);
    test_state();
    test_knobs();
    test_audio();
    test_randomize();
    test_presets();
    if (argc > 1) {
        char path[512];
        snprintf(path, sizeof path, "%s/chain_params.json", argv[1]);
        FILE *f = fopen(path, "w");
        if (f) { fputs(get(in, "chain_params"), f); fclose(f); }
    }
    api->destroy_instance(in);
    printf("adapter: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
