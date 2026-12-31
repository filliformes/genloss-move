/* Random knobs, loud and broken input: output stays finite and bounded, and the engine recovers.
 *   fuzz [seed [blocks]] */
#include "../src/engine/genloss.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned s = 7; static unsigned r(void) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
static float u(void) { return (r() & 0xffffff) / 16777216.0f; }
static int bad(float x) { union { float f; unsigned u; } v; v.f = x; return (v.u & 0x7f800000u) == 0x7f800000u; }
int main(int c, char **v) {
    if (c > 1) s = atoi(v[1]) * 2654435761u + 1;
    genloss_t *e = gl_create(44100); float l[128], q[128], pk = 0; long blocks = c > 2 ? atol(v[2]) : 150000;
    for (long b = 0; b < blocks; b++) {
        if (r() % 20 == 0) { int id = r() % GL_COUNT; const gl_param_t *p = &GL_INFO[id]; gl_set(e, id, r() % 4 == 0 ? (r() & 1 ? p->min : p->max) : p->min + u() * (p->max - p->min)); }
        float g = r() % 3 ? 1 : 0; for (int i = 0; i < 128; i++) { l[i] = g * (2 * u() - 1); q[i] = g * (r() & 1 ? 1 : -1); }
        int poison = r() % 20000 == 0; if (poison) { union { unsigned u; float f; } n = { 0x7fc00000u }; l[5] = n.f; }
        gl_render(e, l, q, l, q, 128);
        for (int i = 0; i < 128; i++) { if (bad(l[i]) || bad(q[i])) { if (!poison) { printf("not finite, block %ld\n", b); return 1; } } else { float a = l[i] < 0 ? -l[i] : l[i]; if (a > pk) pk = a; } }
        if (pk > 1.01f) { printf("too loud %f block %ld\n", pk, b); return 1; }
    }
    gl_reset(e); gl_set(e, GL_NOISE, 0); gl_set(e, GL_CRACKLE, 0); gl_set(e, GL_GATE, 1); memset(l, 0, sizeof l); memset(q, 0, sizeof q);
    for (int b = 0; b < 4000; b++) { memset(l, 0, sizeof l); memset(q, 0, sizeof q); gl_render(e, l, q, l, q, 128); }
    float m = 0; for (int i = 0; i < 128; i++) { float a = fabsf(l[i]), c2 = fabsf(q[i]); if (a > m) m = a; if (c2 > m) m = c2; } printf("fuzz ok, peak %.2f, silence %g\n", pk, m); gl_destroy(e); return m > 1e-4f; }
