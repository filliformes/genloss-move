/* Loads a built genloss.so the way Schwung does, checks it and times it. For the Move itself.
 *   device <genloss.so> [cold]   exit 1 on a failed check
 * WARNING: a run with "cold" on 2026-12-30 went with 62 audio-dropouts messages from Move in 48 s, even at nice 19: it floods the cache
 * and memory that all cores share. Never run it while the Move is being played or recorded.
 * Built with src/engine/genloss.c, so the .so can be compared with the engine that probe.c measures. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/dsp/audio_fx_api_v2.h"
#include "../src/engine/genloss.h"

#define N 128
#define PERIOD_US 2902.5                /* 128 / 44100 */
static int bad;
static void check(int ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) bad = 1; }
static double us(clockid_t c) { struct timespec t; clock_gettime(c, &t); return t.tv_sec * 1e6 + t.tv_nsec * 1e-3; }
static int cmp(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return (d > 0) - (d < 0); }
static uint32_t R = 77;
static float rn(void) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return (float)(int32_t)R / 2147483648.0f; }

/* a kick twice a second, a chord and some noise, peaking near -3 dBFS */
static void music(int16_t *io, long t0) {
    for (int i = 0; i < N; i++) {
        double t = (double)(t0 + i) / 44100, k = fmod(t, 0.5);
        double kick = 0.42 * exp(-9 * k) * sin(6.2831853 * (48 * k + 3.2 * (1 - exp(-40 * k))));
        double ch = 0.05 * (sin(1382.3 * t) + sin(1741.6 * t) + sin(2071.0 * t)), ns = 0.02 * rn();
        io[2 * i] = (int16_t)(32767 * (kick + ch + ns)); io[2 * i + 1] = (int16_t)(32767 * (kick + ch * 0.8 - ns));
    }
}

static const struct { const char *name, *set; } CASE[] = {
    {"defaults",            ""},
    {"mix 0",               "mix=0"},
    {"all off",             "age=0 noise=0 wow=0 flutter=0"},
    {"overdrive full",      "gain_type=Overdrive gain=1"},
    {"compressor full",     "sustain=1"},
    {"band-pass filter",    "filter=0.5 cutoff=0.4"},
    {"age 60",              "age=60"},
    {"everything at once",  "age=60 noise=1 crackle=1 wow=1 wow_rate=3 flutter=1 flut_rate=15 gain_type=Overdrive gain=1 filter=0.5 cutoff=0.4 sustain=1 attack=0 release=0 mix=0.5"},
};

static void set_all(audio_fx_api_v2_t *a, void *in, const char *s) {
    char b[512], *p, *save; snprintf(b, sizeof b, "%s", s);
    for (p = strtok_r(b, " ", &save); p; p = strtok_r(NULL, " ", &save)) { char *v = strchr(p, '='); *v++ = 0; a->set_param(in, p, v); }
}

int main(int c, char **v) {
    if (c < 2) return 2;
    double t = us(CLOCK_MONOTONIC);
    void *h = dlopen(v[1], RTLD_NOW | RTLD_LOCAL);
    if (!h) { printf("FAIL dlopen: %s\n", dlerror()); return 1; }
    audio_fx_init_v2_fn init = (audio_fx_init_v2_fn)dlsym(h, AUDIO_FX_INIT_V2_SYMBOL);
    if (!init) { printf("FAIL no %s\n", AUDIO_FX_INIT_V2_SYMBOL); return 1; }
    static host_api_v1_t host; host.api_version = 1; host.sample_rate = 44100; host.frames_per_block = N;
    audio_fx_api_v2_t *a = init(&host);
    printf("dlopen + init %.0f us\n", us(CLOCK_MONOTONIC) - t);
    check(a && a->api_version == 2, "API v2");
    if (!a) return 1;
    t = us(CLOCK_MONOTONIC); void *in = a->create_instance(".", NULL);
    printf("create_instance %.0f us\n", us(CLOCK_MONOTONIC) - t);
    check(in != NULL, "instance"); if (!in) return 1;

    /* parameters through the .so */
    static char buf[16384]; int ok = 1;
    for (int i = 0; i < GL_COUNT; i++) if (a->get_param(in, GL_INFO[i].key, buf, sizeof buf) <= 0) { ok = 0; printf("  no %s\n", GL_INFO[i].key); }
    check(ok, "every parameter answers");
    check(a->get_param(in, "chain_params", buf, sizeof buf) > 100, "chain_params");
    set_all(a, in, CASE[7].set);
    static char st[4096], st2[4096]; int n = a->get_param(in, "state", st, sizeof st);
    void *b = a->create_instance(".", NULL); a->set_param(b, "state", st);
    int m = a->get_param(b, "state", st2, sizeof st2);
    check(n > 0 && n == m && !strcmp(st, st2), "state saved and restored in a second instance");
    a->destroy_instance(b); a->destroy_instance(in);

    /* the .so gives the same samples as the engine under test */
    static int16_t io[2 * N]; float l[N], r[N]; int worst = 0;
    in = a->create_instance(".", NULL); genloss_t *e = gl_create(44100);
    for (long k = 0; k < 4000; k++) {
        music(io, k * N);
        for (int i = 0; i < N; i++) { l[i] = io[2 * i] / 32768.0f; r[i] = io[2 * i + 1] / 32768.0f; }
        gl_render(e, l, r, l, r, N); a->process_block(in, io, N);
        for (int i = 0; i < N; i++) { int d = abs((int)lrintf(l[i] * 32768) - io[2 * i]); if (d > worst && fabsf(l[i]) < 0.999f) worst = d; }
    }
    printf("  largest difference from the engine: %d of 32768\n", worst);
    check(worst <= 1, "the .so sounds like the engine that probe.c measures");
    a->destroy_instance(in); gl_destroy(e);

    /* time per block. "cold" walks 2 MB between blocks, as the other modules in a chain would. */
    static char junk[2 << 20]; static double q[6000], w[6000];
    printf("\n%-20s %8s %8s %8s | %8s %8s   of one block (%.0f us)\n", "us per 128 frames", "median", "99.9 %", "max cpu", "cold med", "cold 99%", PERIOD_US);
    for (size_t k = 0; k < sizeof CASE / sizeof *CASE; k++) {
        double med[2] = {0}, hi[2] = {0}, mx = 0;
        for (int cold = 0; cold <= (c > 2 && !strcmp(v[2], "cold")); cold++) {
            in = a->create_instance(".", NULL); set_all(a, in, CASE[k].set);
            int cnt = cold ? 1500 : 6000;
            for (int j = 0; j < cnt; j++) {
                music(io, (long)j * N);
                if (cold) for (size_t x = 0; x < sizeof junk; x += 64) junk[x]++;
                double c0 = us(CLOCK_THREAD_CPUTIME_ID), t0 = us(CLOCK_MONOTONIC);
                a->process_block(in, io, N);
                q[j] = us(CLOCK_MONOTONIC) - t0; w[j] = us(CLOCK_THREAD_CPUTIME_ID) - c0;
            }
            qsort(q, (size_t)cnt, sizeof *q, cmp); qsort(w, (size_t)cnt, sizeof *w, cmp);
            med[cold] = q[cnt / 2]; hi[cold] = cold ? q[cnt * 99 / 100] : q[cnt * 999 / 1000]; if (!cold) mx = w[cnt - 1];
            a->destroy_instance(in);
        }
        printf("%-20s %8.1f %8.1f %8.1f | %8.1f %8.1f   %.2f %% (cold %.2f %%)\n", CASE[k].name, med[0], hi[0], mx, med[1], hi[1], 100 * med[0] / PERIOD_US, 100 * med[1] / PERIOD_US);
    }

    /* silence after sound: tails must not become slow denormals */
    in = a->create_instance(".", NULL); set_all(a, in, "noise=0 crackle=0 age=40 sustain=1 filter=0.5 cutoff=0.4");
    for (int j = 0; j < 500; j++) { music(io, (long)j * N); a->process_block(in, io, N); }
    double early = 0, late = 0;
    for (int j = 0; j < 20000; j++) {
        memset(io, 0, sizeof io); double t0 = us(CLOCK_MONOTONIC); a->process_block(in, io, N); q[j % 1000] = us(CLOCK_MONOTONIC) - t0;
        if (j == 999 || j == 19999) { qsort(q, 1000, sizeof *q, cmp); if (j == 999) early = q[500]; else late = q[500]; }
    }
    printf("\nsilence: %.1f us per block at first, %.1f us after a minute\n", early, late);
    check(late < early * 1.3 + 2, "no slow-down on silence");
    a->destroy_instance(in); dlclose(h);
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad;
}
