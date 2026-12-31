/* GenLoss: the factory presets. Author: Filliformes. License: MIT.
 * One value per GL_PARAMS row, in the same order. A preset sets every knob. Names: 14 characters at most, append-only once
 * released (sets store the name). Preset 1 is the GL_PARAMS defaults. Wide Drift and Ambient Noise were
 * made by ear on the Move, value for value. Drops and Snags are off, except in the two presets that are about them. */
#ifndef GENLOSS_PRESETS_H
#define GENLOSS_PRESETS_H

/*  name            mix   age noise  crackle wow   wowHz  flut   flutHz  boost/od gain  shape  cutoff level  atk   rel    sus   gate spread drops snags dry classic */
#define GL_PRESETS(X) \
 X("Default",      1,     12, 0.15f, 0,      0.15f, 0.5f,  0.10f, 7,      0, 0,     0,     1,     0,     0.63f, 0.50f, 0,     1, 0.25f, 0, 0, 0, 0) \
 X("Fresh Tape",   1,     3,  0.05f, 0,      0.06f, 0.5f,  0.04f, 7,      0, 0.15f, 0,     1,     0,     0.63f, 0.50f, 0.15f, 1, 0.25f, 0, 0, 0, 0) \
 X("Wide Drift",   1,     14, 0.13f, 0.40f,  0.46f, 0.4f,  0.02f, 11,     1, 0,     0,     0.73f, 0.12f, 0.39f, 0.56f, 0,     1, 0.97f, 0, 0, 0, 0) \
 X("Ambient Noise",1,    12, 0.805f,0.54f,  0,     3,     0,     4,      0, 0.33f, 0.25f, 0.775f,0.66f, 0.98f, 0.925f,0.29f, 0, 1,     0, 0, 0, 0) \
 X("Old Mixtape",  1,     28, 0.28f, 0.15f,  0.25f, 0.6f,  0.18f, 8,      0, 0.30f, 0,     0.85f, -1,    0.63f, 0.50f, 0.30f, 1, 0.40f, 0, 0, 0, 0) \
 X("Worn Out",     1,     55, 0.33f, 0.30f,  0.32f, 0.7f,  0.25f, 8,      0, 0.20f, 0,     0.85f, 0,     0.63f, 0.50f, 0.25f, 1, 0.55f, 1, 1, 0, 0) \
 X("Big Pump",     1,     10, 0.12f, 0,      0.10f, 0.5f,  0.05f, 7,      0, 0.20f, 0,     1,     1,     0.30f, 0.45f, 0.90f, 1, 0.25f, 0, 0, 0, 0) \
 X("Seasick",      1,     18, 0.15f, 0,      0.75f, 0.8f,  0.12f, 6,      0, 0.10f, 0,     0.90f, 0,     0.63f, 0.50f, 0.20f, 1, 0.47f, 0, 0, 0, 0) \
 X("Tape Chorus",  0.50f, 8,  0.08f, 0,      0.35f, 0.6f,  0.10f, 6,      0, 0.10f, 0,     1,     0,     0.63f, 0.50f, 0,     1, 0.70f, 0, 0, 1, 0) \
 X("Radio",        1,     25, 0.25f, 0.20f,  0.12f, 0.5f,  0.15f, 9,      1, 0.50f, 0.45f, 0.62f, 6,     0.40f, 0.40f, 0.50f, 1, 0.25f, 0, 0, 0, 0) \
 X("Crunch",       1,     8,  0.12f, 0,      0.08f, 0.5f,  0.08f, 7,      1, 0.75f, 0,     0.90f, -2.5f, 0.45f, 0.40f, 0.45f, 1, 0.25f, 0, 0, 0, 0) \
 X("Old Sampler",  1,     4,  0.10f, 0,      0,     0.5f,  0,     7,      0, 0.40f, 0,     0.88f, -1,    0.50f, 0.35f, 0.35f, 1, 0.25f, 0, 0, 0, 0.40f) \
 X("Broken Deck",  1,     60, 0.40f, 0.45f,  0.50f, 1.8f,  0.50f, 10,     1, 0.30f, 0.10f, 0.80f, 0,     0.50f, 0.60f, 0.40f, 1, 1,     1, 1, 0, 0.15f)
#endif
