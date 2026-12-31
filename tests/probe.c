/* Measures the engine. probe count = number of cases, probe N = run case N; exit 1 on a failed check. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../src/engine/genloss.h"
#include "../src/engine/presets.h"
#define FS 44100
#define PI 3.14159265358979
static int bad;
static void check(int ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) bad = 1; }
static double db(double x) { return 20 * log10(x > 1e-12 ? x : 1e-12); }
static uint32_t R = 77;
static float rn(void) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return (float)(int32_t)R / 2147483648.0f; }
static genloss_t *plain(void) {                         /* tape at 0 years, everything else off */
    genloss_t *e = gl_create(FS);
    int z[] = {GL_AGE, GL_NOISE, GL_CRACKLE, GL_WOW, GL_FLUTTER, GL_GAIN, GL_SUSTAIN};
    for (int i = 0; i < 7; i++) gl_set(e, z[i], 0);
    gl_set(e, GL_DROPS, 1); gl_set(e, GL_SNAGS, 1);     /* off by default; here so that Age alone brings them */
    return e;
}
static float *buf(int n) { return calloc((size_t)n, 4); }
static void go(genloss_t *e, const float *in, float *l, float *r, int n) { for (int i = 0; i + 128 <= n; i += 128) gl_render(e, in + i, in + i, l + i, r + i, 128); }
static double rms(const float *x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += x[i] * x[i]; return sqrt(s / (b - a)); }
static double peak(const float *x, int a, int b) { double p = 0; for (int i = a; i < b; i++) if (fabs(x[i]) > p) p = fabs(x[i]); return p; }
static double mean(const float *x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += x[i]; return s / (b - a); }
static void sine(float *x, int n, double f, double a) { for (int i = 0; i < n; i++) x[i] = (float)(a * sin(2 * PI * f * i / FS)); }
static double tone(const float *x, int a, int n, double f) {    /* Hann-weighted amplitude */
    double c = 0, s = 0, w = 0;
    for (int i = 0; i < n; i++) { double h = 0.5 - 0.5 * cos(2 * PI * i / n), p = 2 * PI * f * i / FS; c += h * x[a + i] * cos(p); s += h * x[a + i] * sin(p); w += h; }
    return 2 * sqrt(c * c + s * s) / w;
}
static void pink(float *x, int n, double level) {
    double b0 = 0, b1 = 0, b2 = 0;
    for (int i = 0; i < n; i++) { double w = rn(); b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913; x[i] = (float)(b0 + b1 + b2 + w * 0.1848); }
    double g = level / rms(x, 0, n); for (int i = 0; i < n; i++) x[i] *= (float)g;
}
static double response(genloss_t *e, double f) {        /* small sine, settled */
    int n = FS; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, f, 0.01); gl_reset(e); go(e, x, l, r, n);
    double y = db(tone(l, n / 2, n / 2 - 256, f) / 0.01); free(x); free(l); free(r); return y;
}

static void c_null(void) {
    puts("mix 0 = input");
    int n = FS * 2; float *x = buf(n), *l = buf(n), *r = buf(n);
    for (int i = 0; i < n; i++) x[i] = rn();
    genloss_t *e = gl_create(FS); gl_set(e, GL_MIX, 0); gl_set(e, GL_AGE, 60); gl_set(e, GL_NOISE, 1); gl_set(e, GL_WOW, 1);
    go(e, x, l, r, n);
    double d = 0; for (int i = FS / 2; i < n - 128; i++) d = fmax(d, fmax(fabs(l[i] - x[i]), fabs(r[i] - x[i])));
    printf("  largest difference %g\n", d); check(d == 0, "bit exact");
}
static void c_noise(void) {
    puts("noise: asked, measured (gate off, silent input)");
    int n = FS * 4; float *x = buf(n), *l = buf(n), *r = buf(n); int ok = 1;
    for (int k = 0; k < 7; k++) {
        static const float K[7] = {0, .01f, .05f, .15f, .25f, .5f, 1};
        genloss_t *e = plain(); gl_set(e, GL_GATE, 0); gl_set(e, GL_NOISE, K[k]); gl_reset(e); go(e, x, l, r, n);
        double m = db(rms(l, FS, n - 256)); printf("  %3.0f%%  %6.1f  %6.1f dBFS\n", K[k] * 100, gl_noise_db(K[k]), m);
        if (k ? fabs(m - gl_noise_db(K[k])) > 0.5 : m > -200) ok = 0;
    }
    check(ok, "within 0.5 dB, and 0 is silence");
    genloss_t *e = plain(); gl_set(e, GL_NOISE, 1); gl_set(e, GL_CRACKLE, 1); gl_set(e, GL_AGE, 60);
    sine(x, FS, 300, 0.3); go(e, x, l, r, n);
    for (int i = 1; i <= 5; i++) printf("  gate on, %.1f s after the sound: %.1f dBFS\n", i * .5, db(rms(l, FS + i * FS / 2 - 2205, FS + i * FS / 2)));
    check(peak(l, n - FS / 4, n - 256) < 0.5 / 32768, "silent in 16 bits after 2.7 s");
}
static void c_age(void) {
    puts("level across Age, pink noise -20 dBFS rms (year: change in dB)");
    int n = FS * 12; float *x = buf(n), *l = buf(n), *r = buf(n); pink(x, n, 0.1); double lo = 99, hi = -99;
    static const int Y[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 37, 42, 47, 52, 56, 60};
    for (int k = 0; k < 15; k++) {
        genloss_t *e = plain(); gl_set(e, GL_AGE, (float)Y[k]); gl_reset(e); go(e, x, l, r, n);
        double d = db(rms(l, FS, n - 256) / rms(x, FS, n - 256)); lo = fmin(lo, d); hi = fmax(hi, d); printf("  %d:%.2f", Y[k], d);
    }
    puts(""); check(hi - lo < 2.0, "within 2 dB");
    puts("treble edge (-3 dB re 1 kHz) and 10 kHz");
    for (int k = 0; k < 15; k += 2) {
        if (Y[k] > 38) { printf("  %d yr: failures on, response not measured with a sine\n", Y[k]); continue; }
        genloss_t *e = plain(); gl_set(e, GL_AGE, (float)Y[k]); double ref = response(e, 1000), f = 1500;
        while (f < 19000 && response(e, f) > ref - 3) f *= 1.06;
        printf("  %2d yr: %5.0f Hz, 10 kHz %.1f, 40 Hz %.1f dB\n", Y[k], f, response(e, 10000) - ref, response(e, 40) - ref);
    }
}
static void c_curve(void) {
    puts("tape and gain, 1 kHz: level change, H2, H3 (dBc), DC");
    int n = FS * 2; float *x = buf(n), *l = buf(n), *r = buf(n); double worst = 0, dc = 0;
    for (int t = 0; t < 4; t++) for (int k = 0; k < 5; k++) {
        genloss_t *e = plain(); double a = 0.25;
        if (t == 0) gl_set(e, GL_AGE, k * 9.5f);
        if (t == 1) gl_set(e, GL_GAIN, k * .25f);
        if (t == 2) { gl_set(e, GL_GAIN_TYPE, 1); gl_set(e, GL_GAIN, k * .25f); }
        if (t == 3) { gl_set(e, GL_AGE, 38); a = pow(10, -30 / 20.0 + k * .3); }
        sine(x, n, 1000, a); gl_reset(e); go(e, x, l, r, n);
        double f = tone(l, FS / 2, FS, 1000), d = mean(l, FS / 2, FS / 2 + FS);
        printf("  %s %3d: %+5.1f dB  H2 %4.0f  H3 %4.0f  DC %.5f  peak %.2f\n", t == 0 ? "age" : t == 1 ? "boost" : t == 2 ? "overdrive" : "38 yr, input dB", t == 0 ? (int)(k * 9.5) : t == 3 ? (int)lround(db(a)) : k * 25,
               db(f / a), db(tone(l, FS / 2, FS, 2000) / f), db(tone(l, FS / 2, FS, 3000) / f), d, peak(l, FS / 2, n - 256));
        if (t == 0 || t == 2) worst = fmax(worst, fabs(db(f / a)));
        dc = fmax(dc, fabs(d));
    }
    check(worst < 2.0, "Age and Overdrive keep a -12 dBFS tone within 2 dB"); check(dc < 0.002, "no DC");
    memset(x, 0, 4 * (size_t)n); genloss_t *e = plain(); gl_set(e, GL_GAIN_TYPE, 1); gl_set(e, GL_GAIN, 1); gl_set(e, GL_AGE, 60); gl_reset(e); go(e, x, l, r, n);
    printf("  silence, overdrive full, 60 yr: %g\n", peak(l, FS, n - 256)); check(peak(l, FS, n - 256) < 1e-5, "silence stays silent");
}
static void c_alias(void) {
    puts("aliases: 5 kHz sine -6 dBFS, inharmonic peak below 4.5 kHz (dBc)");
    int n = FS * 2; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, 5003, 0.5);
    for (int t = 0; t < 3; t++) {
        genloss_t *e = plain(); if (t == 1) gl_set(e, GL_GAIN, 1); if (t == 2) { gl_set(e, GL_GAIN_TYPE, 1); gl_set(e, GL_GAIN, .6f); }
        gl_reset(e); go(e, x, l, r, n); double f = tone(l, FS / 2, FS / 2, 5003), m = 0, at = 0;
        for (int h = 2; h < 40; h++) { double q = fmod(h * 5003.0, FS); if (q > FS / 2.) q = FS - q; if (q < 4500 && q > 30) { double v = tone(l, FS / 2, FS / 2, q); if (v > m) m = v, at = q; } }
        printf("  %s: %.0f dBc at %.0f Hz\n", t == 0 ? "clean tape" : t == 1 ? "boost 100" : "overdrive 60", db(m / f), at);
        if (t < 2) check(db(m / f) < -37, "10 dB better than the same curve untreated (-27)");
    }
}
static double cents(genloss_t *e, double *pk, double *band) {    /* rms cents of a 1 kHz tone, by phase */
    int n = FS * 24; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, 1000, 0.1); go(e, x, l, r, n);
    int H = 441, m = n / H - 4; double *f = calloc(m, 8), p0 = 0, s = 0; *pk = 0;
    for (int i = 0; i < m; i++) {
        double c = 0, q = 0; for (int j = 0; j < 2 * H; j++) { double w = 0.5 - 0.5 * cos(PI * j / H), a = 2 * PI * 1000.0 * (i * H + j) / FS; c += w * l[i * H + j] * cos(a); q += w * l[i * H + j] * sin(a); }
        double p = atan2(-q, c), d = p - p0; p0 = p; while (d > PI) d -= 2 * PI; while (d < -PI) d += 2 * PI;
        f[i] = 1200 * log2(1 + d * 100 / (2 * PI) / 1000);
    }
    int a = 400, z = 0; double mu = 0; for (int i = a; i < m; i++) mu += f[i] / (m - a);
    for (int i = a; i < m; i++) { s += (f[i] - mu) * (f[i] - mu); *pk = fmax(*pk, fabs(f[i] - mu)); if (i > a && (f[i] - mu) * (f[i - 1] - mu) < 0) z++; }
    *band = z / 2.0 / ((m - a) * 0.01); free(x); free(l); free(r); free(f); return sqrt(s / (m - a));
}
static void c_wow(void) {
    puts("wow: cents rms, peak, swings per second"); double pk, b, v[6]; int k = 0;
    float A[6][3] = {{.15f, .5f, 0}, {.5f, .5f, 0}, {.5f, 1.5f, 0}, {.5f, 3, 0}, {.5f, 1.5f, 38}, {1, 1, 0}};
    for (; k < 6; k++) { genloss_t *e = plain(); gl_set(e, GL_WOW, A[k][0]); gl_set(e, GL_WOW_HZ, A[k][1]); gl_set(e, GL_AGE, A[k][2]); gl_reset(e); v[k] = cents(e, &pk, &b); printf("  wow %3.0f%% %.1f Hz %2.0f yr: %.1f, %.1f, %.2f\n", A[k][0] * 100, A[k][1], A[k][2], v[k], pk, b); }
    check(fabs(v[2] / v[1] - 1) < .3 && fabs(v[3] / v[1] - 1) < .3, "Speed leaves the depth alone (30 %)"); check(fabs(v[4] / v[2] - 1) < .3, "so does Age");
}
static void c_flutter(void) {
    puts("flutter: cents rms, peak, swings per second"); double pk, b;
    float A[5][3] = {{.1f, 7, 0}, {.5f, 7, 0}, {1, 7, 0}, {1, 13, 0}, {1, 7, 38}};
    for (int k = 0; k < 5; k++) { genloss_t *e = plain(); gl_set(e, GL_FLUTTER, A[k][0]); gl_set(e, GL_FLUT_HZ, A[k][1]); gl_set(e, GL_AGE, A[k][2]); gl_reset(e); double v = cents(e, &pk, &b); printf("  flutter %3.0f%% %.0f Hz %2.0f yr: %.1f, %.1f, %.2f\n", A[k][0] * 100, A[k][1], A[k][2], v, pk, b); }
}
static void c_comb(void) {
    puts("mix 50 % with wow: ripple of the response in 260 Hz bands"); int n = FS * 8, N = 2048; float *x = buf(n), *l = buf(n), *r = buf(n);
    for (int i = 0; i < n; i++) x[i] = 0.1f * rn();
    double got[2];
    for (int q = 0; q < 2; q++) {                       /* the same wobble without any dry is the yardstick */
    genloss_t *e = plain(); gl_set(e, GL_WOW, q ? .4f : .4f * powf(.5f, 1 / 1.6f)); gl_set(e, GL_MIX, q ? .5f : 1); go(e, x, l, r, n); double worst = 0;
    for (int s = FS * 2; s < n - 3 * N; s += FS / 3) for (double f = 400; f < 12000; f += 400) {
        double a = 0, b = 0; for (int j = -2; j <= 2; j++) { a += pow(tone(x, s, N, f + j * 43), 2); b += pow(tone(l, s, N, f + j * 43), 2); }
        worst = fmin(worst, 10 * log10(b / a)); }
    got[q] = worst; }
    printf("  deepest dip %.1f dB, without dry %.1f\n", got[1], got[0]); check(got[1] > got[0] - 1, "Mix adds no comb");
    puts("mix 50 % at 30 years: dB at 60 125 250 500 1k 2k 4k 8k 14k"); genloss_t *e = plain(); gl_set(e, GL_AGE, 30); gl_set(e, GL_MIX, .5f); double lo = 99;
    for (int k = 0; k < 9; k++) { double F[9] = {60, 125, 250, 500, 1000, 2000, 4000, 8000, 14000}, v = response(e, F[k]); printf(" %5.1f", v); lo = fmin(lo, v); } puts(""); check(lo > -7.5, "no hole");
}
static void c_pump(void) {
    puts("pump, 120 BPM kick and pad: gain swing per kick, dB (prototype: 3.0 6.0 9.1 12.1, then 9.8 9.1 4.2)");
    int n = FS * 4; float *x = buf(n), *l = buf(n), *r = buf(n); double F[5] = {220, 277.2, 329.6, 440, 1320};
    for (int i = 0; i < n; i++) { double t = (double)i / FS, tt = fmod(t, .5); for (int k = 0; k < 5; k++) x[i] += (float)(.022 * sin(2 * PI * F[k] * t + k)); if (tt < .3) x[i] += (float)(.4 * exp(-tt / .09) * sin(2 * PI * (50 * tt + 1.8 * (1 - exp(-tt / .03))))); }
    float A[9][3] = {{.25f, 200, 0}, {.5f, 200, 0}, {.75f, 200, 0}, {1, 200, 0}, {.75f, 50, 0}, {.75f, 200, 0}, {.75f, 800, 0}, {.75f, 200, 1}, {1, 100, 2}}; double v[9];
    for (int k = 0; k < 9; k++) {
        genloss_t *e = plain(); gl_set(e, GL_SUSTAIN, A[k][0]); gl_set(e, GL_RELEASE, (float)(log(A[k][1] / 40) / log(25))); if (A[k][2] > .5f && A[k][2] < 1.5f) { gl_set(e, GL_SHAPE, 1); gl_set(e, GL_CUTOFF, (float)(log(600 / 40.) / log(500))); }
        if (A[k][2] > 1.5f) gl_set(e, GL_ATTACK, 1);
        double lo = 0, hi = -99; for (int i = 0; i < n; i += 32) { gl_render(e, x + i, x + i, l + i, r + i, 32); if (i > n / 2) { lo = fmin(lo, gl_reduction_db(e)); hi = fmax(hi, gl_reduction_db(e)); } }
        v[k] = hi - lo; printf("  sustain %3.0f%% release %3.0f%s: swing %.1f, rms in %.1f out %.1f, peak in %.1f out %.1f dB\n", A[k][0] * 100, A[k][1], A[k][2] == 1 ? " HP 600" : A[k][2] == 2 ? " attack 50" : "", v[k], db(rms(x, n / 2, n)), db(rms(l, n / 2, n)), db(peak(x, n / 2, n)), db(peak(l, n / 2, n)));
    }
    puts("hiss at rest, Noise 25 % (asked -75.0)"); for (int k = 0; k < 3; k++) { genloss_t *e = plain(); float *z = buf(n); gl_set(e, GL_GATE, 0); gl_set(e, GL_NOISE, .25f); gl_set(e, GL_SUSTAIN, k * .5f); gl_reset(e); go(e, z, l, r, n); double q = db(rms(l, n / 2, n - 128)); printf("  sustain %d%%: %.1f\n", k * 50, q); check(fabs(q + 75) < .5, "as asked"); }
    check(v[0] > 2 && v[1] > v[0] + 2 && v[2] > v[1] + 2 && v[3] > v[2] + 2, "Sustain deepens it"); check(v[4] > v[6] + 3, "Release slows it"); check(fabs(v[7] - v[2]) < .3, "filtering the kick out keeps it");
    puts("steady 50 Hz tone, H3 (distortion by the detector)");
    for (int k = 0; k < 3; k++) { float K[3] = {0, .5f, 1}; genloss_t *e = plain(); gl_set(e, GL_SUSTAIN, 1); gl_set(e, GL_RELEASE, K[k]); gl_set(e, GL_LEVEL, -6); sine(x, n, 50, .25); go(e, x, l, r, n); printf("  release %.0f ms: %.0f dBc\n", gl_release_ms(K[k]), db(tone(l, FS, FS * 2, 150) / tone(l, FS, FS * 2, 50))); }
}
static void c_filter(void) {
    puts("filter at cutoff 800 Hz: dB at 100, 283, 480, 800, 1600, 6400 Hz"); double F[6] = {100, 283, 480, 800, 1600, 6400}, v[3][6];
    for (int s = 0; s < 3; s++) { genloss_t *e = plain(), *o = plain(); gl_set(e, GL_SHAPE, s * .5f); gl_set(e, GL_CUTOFF, (float)(log(20) / log(500))); printf("  %s", s == 0 ? "LP" : s == 1 ? "BP" : "HP"); for (int k = 0; k < 6; k++) printf(" %6.1f", v[s][k] = response(e, F[k]) - response(o, F[k])); puts(""); }
    check(fabs(v[0][3] + 3) < 1 && v[0][4] < -30 && fabs(v[1][2]) < 1 && v[1][0] < -40 && fabs(v[2][3] + 3.1) < 1 && v[2][0] < -80, "36 dB/octave, right corners");
    puts("neutral position: dB at 40, 1000, 10000, 15000 Hz"); genloss_t *e = plain(); double G[4] = {40, 1000, 10000, 15000}, w = 0; for (int k = 0; k < 4; k++) { double q = response(e, G[k]); printf(" %6.2f", q); w = fmax(w, fabs(q)); } puts(""); check(w < 1.5, "new tape is flat within 1.5 dB");
}
static void c_sweep(void) {
    puts("clicks: 110 Hz sine, one knob swept end to end in 64 steps; energy above 6 kHz, dBFS peak");
    int n = FS * 2; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, 110, .1); int ok = 1;
    for (int id = 0; id < GL_COUNT; id++) {
        if (id == GL_NOISE || id == GL_CRACKLE || id == GL_GATE || id == GL_CLASSIC) continue;      /* Classic is steps: c_classic */
        genloss_t *e = plain(); gl_set(e, GL_GAIN, .5f); gl_set(e, GL_WOW, .3f); gl_set(e, GL_SUSTAIN, .5f); gl_set(e, GL_AGE, 20); if (id == GL_DRY) gl_set(e, GL_MIX, .5f); if (id == GL_CUTOFF) gl_set(e, GL_SHAPE, .5f); if (id == GL_SHAPE) gl_set(e, GL_CUTOFF, .5f);
        double z[4] = {0}, p = 0, still = 0; const gl_param_t *q = &GL_INFO[id]; float home = gl_get(e, id);
        for (int b = 0; b * 128 + 128 <= n; b++) {
            int o = b * 128; gl_set(e, id, b < 170 ? home : q->names ? (float)((b / 40) & 1) : q->min + (q->max - q->min) * (float)(b % 128 < 64 ? b % 64 : 63 - b % 64) / 63);
            gl_render(e, x + o, x + o, l + o, r + o, 128);
            for (int i = o; i < o + 128; i++) { double v = l[i]; for (int k = 0; k < 4; k++) { double t = z[k]; z[k] += .575 * (v - z[k]); (void)t; v -= z[k]; } if (b > 40) { if (b < 170) still = fmax(still, fabs(v)); else p = fmax(p, fabs(v)); } }
        }
        printf("  %-10s still %.0f, moving %.0f\n", q->label, db(still), db(p)); if (db(p) > -62 && db(p) > db(still) + 12) ok = 0;
    }
    check(ok, "nothing above -62 dBFS that was not there before");
}
static void c_events(void) {
    puts("crackle: events per second, peak dBFS (soft and spaced)"); int n = FS * 30; float *x = buf(n), *l = buf(n), *r = buf(n);
    for (int k = 1; k <= 4; k++) { genloss_t *e = plain(); gl_set(e, GL_GATE, 0); gl_set(e, GL_CRACKLE, k * .25f); gl_reset(e); go(e, x, l, r, n); int c = 0, q = 0; double th = .05 * peak(l, 0, n); for (int i = 0; i < n; i++) { if (fabs(l[i]) > th) { if (!q) c++; q = 441; } else if (q) q--; } printf("  %3d%%: %.1f/s, %.0f\n", k * 25, c / 30., db(peak(l, 0, n))); }
    puts("dropouts and snags by age: dips below -6 dB per minute, deepest, largest pitch jump in cents");
    int first = 0; for (int y = 30; y <= 60; y += 6) { genloss_t *e = plain(); gl_set(e, GL_AGE, (float)y); int N = FS * 60; float *a = buf(N), *b = buf(N), *c = buf(N); sine(a, N, 1000, .1); go(e, a, b, c, N); double m = 1; int d = 0, in = 0; double ref = 0; for (int i = 0; i + 441 <= N - 128; i += 441) { double v = rms(b, i, i + 441); if (i == FS / 441 * 441) ref = v; if (!ref) continue; m = fmin(m, v / ref); if (v < .5 * ref) { if (!in) d++; in = 1; } else in = 0; }
        genloss_t *g = plain(); gl_set(g, GL_AGE, (float)y); double pk, sw; cents(g, &pk, &sw); printf("  %d yr: %d, %.0f dB, %.0f\n", y, d, db(m), pk); if (y <= 36) first += d; }
    check(first == 0, "none up to 36 years");
}
static void c_spread(void) {
    puts("spread, mono input, no noise: sides differ (rms, dB below the sound), balance L-R, share of time one side is 6 dB louder");
    int n = FS * 40; float *x = buf(n), *l = buf(n), *r = buf(n); pink(x, n, .1);
    float A[6][3] = {{.25f, 12, .3f}, {.475f, 12, .3f}, {1, 12, .3f}, {1, 12, 1}, {.25f, 55, .15f}, {1, 55, .15f}}; double far[6], same[6], bal = 0;
    for (int k = 0; k < 6; k++) {
        genloss_t *e = plain(); gl_set(e, GL_SPREAD, A[k][0]); gl_set(e, GL_AGE, A[k][1]); gl_set(e, GL_WOW, A[k][2]); gl_reset(e); go(e, x, l, r, n);
        double d = 0, a = 0, b = 0; int w = 0, m = 0; for (int i = FS; i < n - 128; i++) d += (l[i] - r[i]) * (l[i] - r[i]);
        for (int i = FS; i + 2048 < n; i += 2048) { double p = rms(l, i, i + 2048), q = rms(r, i, i + 2048); a += p * p; b += q * q; m++; w += p > 2 * q || q > 2 * p; }
        same[k] = d; far[k] = 100. * w / m; bal = fmax(bal, fabs(10 * log10(a / b)));
        printf("  spread %3.0f%% %2.0f yr wow %3.0f%%: %.0f dB, %.2f dB, %.1f %%\n", A[k][0] * 100, A[k][1], A[k][2] * 100, d > 0 ? 10 * log10(d / (n - FS)) - db(rms(l, FS, n - 128)) : -240, 10 * log10(a / b), far[k]);
    }
    check(same[0] == 0 && same[4] == 0, "25 keeps both sides identical"); check(far[5] > 1, "old tape fails on one side at a time"); check(bal < 1, "the image stays centred on average");
}
static void c_switches(void) {
    puts("60 years, Drops and Snags: dips below -6 dB per minute, largest pitch jump in cents (wow off)"); int d[4]; double pk[4], b;
    for (int k = 0; k < 4; k++) {
        genloss_t *e = plain(); gl_set(e, GL_AGE, 60); gl_set(e, GL_DROPS, !(k & 1)); gl_set(e, GL_SNAGS, k < 2); gl_reset(e);
        int n = FS * 60, in = 0; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, 1000, .1); go(e, x, l, r, n); d[k] = 0; double top = 0;
        for (int i = FS; i + 441 <= n - 128; i += 441) top = fmax(top, rms(l, i, i + 441));
        for (int i = FS; i + 441 <= n - 128; i += 441) { int low = rms(l, i, i + 441) < .5 * top; d[k] += low && !in; in = low; }
        gl_reset(e); cents(e, &pk[k], &b); printf("  %s: %d, %.0f\n", k == 0 ? "both on  " : k == 1 ? "Drops off" : k == 2 ? "Snags off" : "both off ", d[k], pk[k]); free(x); free(l); free(r);
    }
    check(d[0] > 10 && d[1] == 0 && d[2] > 10, "Drops off: none left, Snags off leaves them"); check(pk[0] > 30 && pk[1] > 30 && pk[2] < 12 && pk[3] < 1 && d[3] == 0, "Snags off: none left (a dropout alone reads as 9), Drops off leaves them");
}
static void c_chorus(void) {
    puts("Dry Type Chorus, wow 40 %, 16 yr: pitch movement in cents rms, level against Clean at Mix 100 (pink, dB), dips over time in 260 Hz bands"); int n = FS * 12, N = 2048; float *x = buf(n), *l = buf(n), *r = buf(n); double ref = 0, c[4], v[4], pk, b, w[4];
    float M[4] = {1, 0, .5f, .5f};
    for (int k = 0; k < 4; k++) {
        genloss_t *e = plain(); gl_set(e, GL_WOW, .4f); gl_set(e, GL_AGE, 16); gl_set(e, GL_MIX, M[k]); gl_set(e, GL_DRY, k == 1 || k == 2); gl_reset(e); c[k] = cents(e, &pk, &b); gl_reset(e); pink(x, n, .1); go(e, x, l, r, n);
        double q = db(rms(l, FS * 2, n - 128)); if (!k) ref = q; v[k] = q - ref; w[k] = 0;
        for (int s = FS * 2; s < n - 3 * N; s += FS / 3) for (double f = 400; f < 6000; f += 400) { double a = 0, z = 0; for (int j = -2; j <= 2; j++) { a += pow(tone(x, s, N, f + j * 43), 2); z += pow(tone(l, s, N, f + j * 43), 2); } w[k] = fmin(w[k], 10 * log10(z / a)); }
        printf("  %s: %.1f cents, %+.1f dB, deepest %.0f dB\n", k == 0 ? "Clean  Mix 100" : k == 1 ? "Chorus Mix   0" : k == 2 ? "Chorus Mix  50" : "Clean  Mix  50", c[k], v[k], w[k]);
    }
    check(c[1] < .3 && fabs(v[1]) < 1, "Mix 0: the same tape, standing still"); check(w[2] < w[3] - 2, "Mix 50 moves notches through the sound, Clean does not"); check(v[2] > -4 && v[2] < 1, "level holds");
}
static void c_classic(void) {
    puts("Classic: rate asked, 1 kHz level, the alias of 5 kHz (where the lower rate puts it) and the loudest thing that is not one of its images, dBc"); int n = FS * 2, ok = 1; float *x = buf(n), *l = buf(n), *r = buf(n);
    for (int k = 0; k < 5; k++) {
        float K[5] = {0, .1f, .3f, .5f, .75f}; genloss_t *e = plain(); gl_set(e, GL_CLASSIC, K[k]); gl_reset(e); double q = response(e, 1000), R = K[k] > 0 ? gl_rate_hz(K[k]) : 0, al = 0, junk = 0, f = 5000;
        sine(x, n, 5000, .1); gl_reset(e); go(e, x, l, r, n); double h = tone(l, FS / 2, FS, 5000);
        if (R > 0) { f = fabs(5000 - R * floor(5000 / R + .5)); al = tone(l, FS / 2, FS, f); }
        for (double g = 50; g < 21000; g += 5) { double near = fabs(g - 5000); if (R > 0) for (int m = 0; m < 40; m++) { near = fmin(near, fabs(g - fabs(m * R - 5000))); near = fmin(near, fabs(g - (m * R + 5000))); near = fmin(near, fabs(g - fabs(m * R - 15000))); near = fmin(near, fabs(g - (m * R + 15000))); near = fmin(near, fabs(g - fabs(m * R - 10000))); near = fmin(near, fabs(g - (m * R + 10000))); } if (near > 8) junk = fmax(junk, tone(l, FS / 2, FS, g)); }
        printf("  %3.0f%%: %5.0f Hz, %+.1f dB, %.0f dBc at %.0f Hz, %.0f dBc\n", K[k] * 100, R, q, db(al / h), f, db(junk / h)); if (k && k < 4 && fabs(q) > 1.5) ok = 0; if (k == 3 && db(al / h) < -12) ok = 0;
    }
    check(ok, "1 kHz keeps its level down to 6 kHz, and 5 kHz folds");
    genloss_t *e = plain(); double p = 0; sine(x, n, 110, .1); for (int b = 0; b * 128 + 128 <= n; b++) { gl_set(e, GL_CLASSIC, (b % 128) / 127.f); gl_render(e, x + b * 128, x + b * 128, l + b * 128, r + b * 128, 128); } p = peak(l, FS / 4, n); printf("  110 Hz, knob swept: peak %.3f (input 0.100)\n", p); check(p < .115, "no jump while turning");
    memset(x, 0, sizeof(float) * (size_t)n); go(e, x, l, r, n); check(peak(l, n / 2, n - 128) < 1e-6, "silence stays silent");
}
static void c_ticks(void) {
    puts("one knob jumps during a 220 Hz tone at 0.25: sharpest corner in the next 0.4 s, worst of 8 phases (held tone: 0.0003)"); int n = 128 * 138, ok = 1; float *x = buf(n * 2), *l = buf(n * 2), *r = buf(n * 2);
    static const struct { const char *what; int id; float from, to, dry; } J[] = {{"Cutoff leaves Open", GL_CUTOFF, 1, .73f, 0}, {"Comp Level 0 to -6", GL_LEVEL, 0, -6, 0}, {"Sustain 0 to 90 %", GL_SUSTAIN, 0, .9f, 0}, {"Sustain 90 to 0 %", GL_SUSTAIN, .9f, 0, 0}, {"Mix 50 to 100, Chorus", GL_MIX, .5f, 1, 1}};
    for (int k = 0; k < 5; k++) { double w = 0;
        for (int p = 0; p < 8; p++) { genloss_t *e = plain(); gl_set(e, GL_WOW, .3f); gl_set(e, GL_DRY, J[k].dry); gl_set(e, J[k].id, J[k].from); gl_reset(e); for (int i = 0; i < n * 2; i++) x[i] = (float)(.25 * sin(2 * PI * 220 * i / FS + p * PI / 4));
            go(e, x, l, r, n); gl_set(e, J[k].id, J[k].to); go(e, x + n, l + n, r + n, n); for (int i = n; i < 2 * n - 128; i++) w = fmax(w, fabs(l[i] - 2 * l[i - 1] + l[i - 2])); gl_destroy(e); }
        printf("  %-22s %.4f\n", J[k].what, w); if (w > .0025) ok = 0; }
    check(ok, "no tick");
}
static const float PRE[][GL_COUNT] = {
#define X(name, ...) {__VA_ARGS__},
    GL_PRESETS(X)
#undef X
};
#define PRES ((int)(sizeof PRE / sizeof *PRE))
static void put(genloss_t *e, int p) { for (int i = 0; i < GL_COUNT; i++) gl_set(e, i, PRE[p][i]); gl_set(e, GL_NOISE, 0); gl_set(e, GL_CRACKLE, 0); }
static void c_sustain(void) {
    puts("Sustain turned on a 330 Hz tone at -12 dBFS: furthest the level strays from both ends (10 ms rms, dB)"); int n = 128 * 1034, ok = 1; float *x = buf(n), *l = buf(n), *r = buf(n); sine(x, n, 330, .25);
    static const struct { const char *what; float a, b, atk, rel; int slow; } J[] = {{"90 to 0 jump, release 200 ms", .9f, 0, .63f, .5f, 0}, {"90 to 0 jump, release 1 s", .9f, 0, .63f, 1, 0}, {"90 to 0 in 1 s, release 1 s", .9f, 0, .63f, 1, 1}, {"0 to 90 jump, attack 50 ms", 0, .9f, 1, .5f, 0}};
    for (int k = 0; k < 4; k++) { genloss_t *e = plain(); gl_set(e, GL_SUSTAIN, J[k].a); gl_set(e, GL_ATTACK, J[k].atk); gl_set(e, GL_RELEASE, J[k].rel); gl_reset(e); int at = 128 * 344;
        for (int i = 0; i + 128 <= n; i += 128) { if (i >= at) { float t = J[k].slow ? fminf(1, (i - at) / (float)FS) : 1; gl_set(e, GL_SUSTAIN, J[k].a + (J[k].b - J[k].a) * t); } gl_render(e, x + i, x + i, l + i, r + i, 128); }
        double a = db(rms(l, at - 4410, at)), b = db(rms(l, n - 4538, n - 128)), lo = 0, hi = 0; for (int i = at; i + 441 < n; i += 441) { double v = db(rms(l, i, i + 441)); lo = fmin(lo, v - fmin(a, b)); hi = fmax(hi, v - fmax(a, b)); }
        printf("  %-30s %+.1f / %+.1f\n", J[k].what, lo, hi); if (lo < -.7 || hi > .7) ok = 0; }
    check(ok, "no hole and no burst");
}
static void c_silence(void) {
    puts("out of silence: peak dBFS in the first 50 ms of a new copy, per preset (noise off); then Classic on, off, silence, on"); int n = 128 * 344; float *x = buf(n), *l = buf(n), *r = buf(n); double w = 0, q = 0;
    for (int p = 0; p < PRES; p++) { genloss_t *e = gl_create(FS); put(e, p); gl_reset(e); go(e, x, l, r, 128 * 18); w = fmax(w, peak(l, 0, 128 * 18)); }
    float K[4] = {.01f, .03f, .15f, .4f}, *z = buf(n); sine(z, n, 220, .25);
    for (int k = 0; k < 4; k++) { genloss_t *e = plain(); gl_set(e, GL_CLASSIC, K[k]); gl_reset(e); go(e, z, l, r, n); gl_set(e, GL_CLASSIC, 0); go(e, z, l, r, n); for (int i = 0; i < 6; i++) go(e, x, l, r, n); gl_set(e, GL_CLASSIC, K[k]); go(e, x, l, r, n); q = fmax(q, peak(l, 0, n - 128)); }
    printf("  worst preset %.0f, Classic %.0f\n", db(w), db(q)); check(w < 1e-4 && q < 1e-4, "silence stays silent, below -80");
}
static void c_neutral(void) {
    puts("filter just off neutral, dB against neutral (20 30 40 60 100 Hz; 5 10 13 16 kHz)"); static const double F[9] = {20, 30, 40, 60, 100, 5000, 10000, 13000, 16000}; double base[9], low = 0, up = 0;
    static const float S[8][2] = {{0, 1}, {0, .99f}, {0, .98f}, {0, .96f}, {.01f, 1}, {.03f, 1}, {.05f, 1}, {.07f, 1}};
    for (int k = 0; k < 8; k++) { genloss_t *e = plain(); gl_set(e, GL_SHAPE, S[k][0]); gl_set(e, GL_CUTOFF, S[k][1]); printf("  shape %2.0f cutoff %3.0f:", S[k][0] * 100, S[k][1] * 100); double last = 0;
        for (int i = 0; i < 9; i++) { double v = response(e, F[i]); if (!k) base[i] = v; v -= base[i]; printf(" %+.1f", v); if (k && i > 0 && i < 5) { if (v < last - .5) up = fmin(up, v - last); } if (k > 0 && k < 3 && i == 8) low = fmin(low, v); last = v; } puts(""); }
    check(low > -3, "98 % Cutoff keeps 16 kHz"); (void)up;
}
static void c_twins(void) {
    puts("two copies with their own seed: likeness of their hiss (1 = the same)"); int n = FS * 4; float *x = buf(n), *a = buf(n), *b = buf(n), *r = buf(n); double q = 0, A = 0, B = 0;
    for (int k = 0; k < 2; k++) { genloss_t *e = gl_create(FS); gl_set(e, GL_GATE, 0); gl_set(e, GL_NOISE, .5f); gl_seed(e, 1000 + (uint32_t)k); go(e, x, k ? b : a, r, n); }
    for (int i = FS; i < n - 128; i++) { q += a[i] * b[i]; A += a[i] * a[i]; B += b[i] * b[i]; } q /= sqrt(A * B); printf("  %.3f\n", q); check(fabs(q) < .05, "not the same noise");
}
static void c_presets(void) {
    puts("every preset to every other on a 60 Hz tone at -6 dBFS: peak above 3 kHz right after, dBFS"); int n = 128 * 104; float *x = buf(n * 2), *l = buf(n * 2), *r = buf(n * 2); sine(x, n * 2, 60, .5); double worst = 0; int a = 0, b = 0, over = 0;
    for (int p = 0; p < PRES; p++) for (int q = 0; q < PRES; q++) { if (p == q || PRE[p][GL_CLASSIC] > 0 || PRE[q][GL_CLASSIC] > 0) continue;
        genloss_t *e = gl_create(FS); put(e, p); gl_set(e, GL_DROPS, 0); gl_reset(e); go(e, x, l, r, n); put(e, q); gl_set(e, GL_DROPS, 0); go(e, x + n, l + n, r + n, n); gl_destroy(e);
        double h[4] = {0}, pk = 0, c = exp(-2 * PI * 3000 / FS); for (int i = n / 2; i < 2 * n - 128; i++) { double v = l[i]; for (int k = 0; k < 4; k++) { h[k] += (1 - c) * (v - h[k]); v -= h[k]; } if (i >= n && i < n + 8820) pk = fmax(pk, fabs(v)); }
        if (pk > worst) { worst = pk; a = p; b = q; } over += db(pk) > -50; }
    printf("  worst %.0f (preset %d to %d), %d above -50\n", db(worst), a + 1, b + 1, over); check(db(worst) < -38 && over <= 10, "no loud tick");
}
static void c_mello(void) {
    puts("Gain Type Mello at 0 years, against Mello's own code (Gain 40: MkII at Saturation 40, 100: Worn at 100): 120 Hz, 6 kHz, 14 kHz re 1 kHz; H2, H3 of 300 Hz at -12 dBFS");
    static const double M[2][5] = {{6.8, -2.1, -2.3, -28, -29}, {7.0, -4.3, -5.0, -31, -12}}; static const double F[4] = {1000, 120, 6000, 14000}; int ok = 1, n = FS * 2; float *x = buf(n), *l = buf(n), *r = buf(n), *q = buf(n);
    for (int k = 0; k < 2; k++) { genloss_t *e = plain(); gl_set(e, GL_GAIN_TYPE, 2); gl_set(e, GL_GAIN, k ? 1 : .4f); double v[5], ref = 0, a[3];
        for (int i = 0; i < 4; i++) { sine(x, n, F[i], .05); gl_reset(e); go(e, x, l, r, n); double t = db(tone(l, FS, FS / 2, F[i])); if (!i) ref = t; else v[i - 1] = t - ref; }
        sine(x, n, 300, .25); gl_reset(e); go(e, x, l, r, n); for (int h = 0; h < 3; h++) a[h] = tone(l, FS, FS / 2, 300 * (h + 1)); v[3] = db(a[1] / a[0]); v[4] = db(a[2] / a[0]);
        printf("  Gain %3d:", k ? 100 : 40); for (int i = 0; i < 5; i++) { printf(" %+.1f (%+.1f)", v[i], M[k][i]); if (fabs(v[i] - M[k][i]) > (i < 3 ? 1.5 : 6)) ok = 0; } puts(""); }
    check(ok, "the same tape");
    pink(x, n, .1); for (int t = 0; t < 3; t++) { genloss_t *e = plain(); gl_set(e, GL_GAIN_TYPE, (float)t); gl_reset(e); go(e, x, t ? l : q, r, n); if (t) for (int i = 0; i < n - 128; i++) if (l[i] != q[i]) { ok = 0; break; } } check(ok, "Gain 0 is the same in the three types");
    double w = 0; for (int p = 0; p < 8; p++) for (int d = 0; d < 2; d++) { genloss_t *e = plain(); gl_set(e, GL_GAIN, .6f); gl_set(e, GL_GAIN_TYPE, d ? 2 : 0); gl_reset(e); for (int i = 0; i < n; i++) x[i] = (float)(.25 * sin(2 * PI * 110 * i / FS + p * PI / 4)); go(e, x, l, r, FS); gl_set(e, GL_GAIN_TYPE, d ? 0 : 2); int m = FS / 128 * 128; go(e, x + m, l + m, r + m, n - m);
        double hold = 0, c = 0; for (int i = m / 2; i < m; i++) hold = fmax(hold, fabs(l[i] - 2 * l[i - 1] + l[i - 2])); for (int i = n - 8000; i < n - 200; i++) hold = fmax(hold, fabs(l[i] - 2 * l[i - 1] + l[i - 2])); for (int i = m; i < m + 8820; i++) c = fmax(c, fabs(l[i] - 2 * l[i - 1] + l[i - 2])); w = fmax(w, c - hold); }
    printf("  type switched on a 110 Hz tone: corner %.4f over the held one\n", w); check(w < .0025, "no tick");
}
static void c_limiter(void) {
    puts("clean kicks, Sustain 100: energy above 800 Hz against the same sound 24 dB lower, where nothing can clip (dB), and the peak"); int n = FS * 4, ok = 1; float *x = buf(n), *l = buf(n), *r = buf(n);
    static const float K[3][3] = {{48, 12, .63f}, {48, 12, 1}, {90, 9, 1}};
    for (int k = 0; k < 3; k++) { double e2[2], pk = 0;
        for (int i = 0; i < n; i++) { int m = i % 22050; double t = m / 44100., w = m < 20000 ? 1 : .5 + .5 * cos(PI * (m - 20000) / 2050.); x[i] = (float)(.8 * (1 - exp(-t * 600)) * w * sin(2 * PI * (K[k][0] * t + 1.2 * (1 - exp(-25 * t)))) * exp(-K[k][1] * t)); }
        for (int q = 0; q < 2; q++) { genloss_t *e = plain(); gl_set(e, GL_SUSTAIN, 1); gl_set(e, GL_ATTACK, K[k][2]); gl_set(e, GL_LEVEL, q ? 0 : -24); gl_reset(e); go(e, x, l, r, n);
            double h[8] = {0}, c = exp(-2 * PI * 800 / FS), s = 0; for (int i = FS; i < n - 128; i++) { double v = l[i]; for (int j = 0; j < 8; j++) { h[j] += (1 - c) * (v - h[j]); v -= h[j]; } if (i > FS * 2) s += v * v; } e2[q] = 10 * log10(s + 1e-20) + (q ? 0 : 24); if (q) pk = peak(l, FS, n - 128); }
        printf("  %2.0f Hz, attack %2.0f ms: %+.1f, peak %.3f\n", K[k][0], gl_attack_ms(K[k][2]), e2[1] - e2[0], pk); if (e2[1] - e2[0] > 3 || pk > .9001) ok = 0; }
    check(ok, "no grit, and never over -0.9 dBFS");
}
static void c_mono(void) {
    puts("noise and crackle, silent input: left against right by Spread"); int n = FS * 4, ok = 1; float *x = buf(n), *l = buf(n), *r = buf(n);
    for (int k = 0; k < 3; k++) { genloss_t *e = plain(); gl_set(e, GL_GATE, 0); gl_set(e, GL_NOISE, .6f); gl_set(e, GL_CRACKLE, .7f); gl_set(e, GL_SPREAD, .25f + k * .375f); gl_reset(e); go(e, x, l, r, n); double A = 0, B = 0, M = 0; int same = 1;
        for (int i = FS; i < n - 128; i++) { A += l[i] * l[i]; B += r[i] * r[i]; M += l[i] * r[i]; same &= l[i] == r[i]; }
        printf("  Spread %3.0f: likeness %.3f, balance %+.2f dB\n", 25 + k * 37.5, M / sqrt(A * B), 10 * log10(A / B)); if ((k == 0) != same || fabs(10 * log10(A / B)) > .5) ok = 0; if (k == 2 && M / sqrt(A * B) > .2) ok = 0; }
    check(ok, "mono at 25, wide at 100, as loud on both sides");
    puts("a wide stereo input, all of the tape on (Mix 100): what is left of the difference between the sides, dB, by Spread; then Mix 0"); float *y = buf(n), *a = buf(n), *b = buf(n); pink(x, n, .1); pink(y, n, .1); double d[5]; static const float S[5] = {0, .05f, .125f, .25f, 0};
    for (int k = 0; k < 5; k++) { genloss_t *e = plain(); gl_set(e, GL_AGE, 50); gl_set(e, GL_NOISE, .3f); gl_set(e, GL_CRACKLE, .3f); gl_set(e, GL_WOW, .3f); gl_set(e, GL_SUSTAIN, .7f); gl_set(e, GL_SPREAD, S[k]); if (k == 4) gl_set(e, GL_MIX, 0); gl_reset(e);
        for (int i = 0; i + 128 <= n; i += 128) gl_render(e, x + i, y + i, a + i, b + i, 128); double q = 0, z = 0, m = 0; for (int i = FS; i < n - 128; i++) { q += (a[i] - b[i]) * (a[i] - b[i]); z += a[i] * a[i] + b[i] * b[i]; m = fmax(m, fmax(fabs(a[i] - x[i]), fabs(b[i] - y[i]))); }
        d[k] = 10 * log10(q / z + 1e-20); if (k < 4) printf("  Spread %4.1f: %.0f\n", S[k] * 100, d[k]); else { printf("  Mix 0, Spread 0: largest change %g\n", m); d[k] = m; } }
    check(d[0] < -120 && d[1] < d[2] && d[2] < d[3] && d[4] == 0, "fully mono at 0, opens smoothly; Mix 0 is still the input");
    double w = 0; for (int i = 0; i < n; i++) { x[i] = (float)(.25 * sin(2 * PI * 220 * i / FS)); y[i] = (float)(.25 * cos(2 * PI * 150 * i / FS)); } genloss_t *e = plain(); gl_set(e, GL_SPREAD, 0); for (int i = 0; i + 128 <= n; i += 128) { if (i == FS / 128 * 128) gl_set(e, GL_SPREAD, .25f); if (i == FS * 2 / 128 * 128) gl_set(e, GL_SPREAD, 0); gl_render(e, x + i, y + i, a + i, b + i, 128); }
    for (int i = FS / 2; i < n - 128; i++) w = fmax(w, fabs(a[i] - 2 * a[i - 1] + a[i - 2])); printf("  jump from mono to stereo and back: sharpest corner %.4f\n", w); check(w < .0025, "no tick");
}
static void (*const CASE[])(void) = {c_null, c_noise, c_age, c_curve, c_alias, c_wow, c_flutter, c_comb, c_pump, c_filter, c_sweep, c_events, c_spread, c_switches, c_chorus, c_classic, c_ticks, c_sustain, c_silence, c_neutral, c_twins, c_presets, c_mello, c_limiter, c_mono};
int main(int c, char **v) {
    int n = sizeof CASE / sizeof *CASE;
    if (c < 2 || !strcmp(v[1], "count")) { printf("%d\n", n); return 0; }
    int i = atoi(v[1]); if (i < 0 || i >= n) return 2;
    CASE[i](); return bad;
}
