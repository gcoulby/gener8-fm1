/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "presets.h"
#include "music.h"

const char *const g8_preset_names[G8_NPRESETS] = {"CHOIR", "AMBIENT", "LOOPS", "BELLS"};

enum { SC_MAJOR = 0, SC_LYDIAN = 1, SC_MAJ_PENT = 6 };

static g8_field *field(g8_patch *p, int i, const char *type, float x, float y, float w, float h0, float h1)
{
    g8_field *f = g8_patch_field(p, i, g8_field_type_find(type), (uint8_t)(1 + i), x, y);
    if (!f)
        return 0;
    if (w > 0.0f)
        f->w = f->h = w;
    f->hnd[0] = h0;
    f->hnd[1] = h1;
    return f;
}

/* The map: Gener8's tenth of a semitone a world unit up the page, and its pan across 1600 units */
static void xy(g8_patch *p, float pan)
{
    g8_field *f = g8_patch_field(p, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    f->axis_min[0] = -pan;
    f->axis_max[0] = pan;
    f->axis_min[1] = 36.0f;
    f->axis_max[1] = 84.0f;
}

/* a sound and its values, in its own units, in parameter order; a value below -999 keeps the default */
static g8_sound *sound(g8_patch *p, int i, const char *type, float x, float y, float size, const float *v, int nv)
{
    g8_sound *s = g8_patch_sound(p, i, g8_sound_type_find(type), (uint8_t)(101 + i), x, y, 0);
    int k;
    if (!s)
        return 0;
    s->size = size;
    for (k = 0; k < nv; k++)
        if (v[k] > -999.0f)
            g8_sound_set(s, k, v[k]);
    return s;
}

#define SOUND(p, i, type, x, y, size, ...)                                                                     \
    do {                                                                                                       \
        static const float V_[] = {__VA_ARGS__};                                                               \
        sound(p, i, type, x, y, size, V_, (int)(sizeof V_ / sizeof V_[0]));                                    \
    } while (0)

static void motion(g8_motion *m, int type, float beats, float size, float shape)
{
    m->type = (uint8_t)type;
    m->beats = beats;
    m->size = size;
    m->shape = shape;
}

static void choir(g8_patch *p)
{
    g8_field *f;
    p->seed = 808u;
    p->tempo = 50.0f;
    p->root = 2;
    p->scale = SC_LYDIAN;
    xy(p, 0.5f);
    field(p, 1, "SHIMMER", 0.0f, 0.0f, 1400.0f, 0.85f, 0.45f);
    f = field(p, 2, "FILTER", 0.0f, 0.0f, 400.0f, 0.2f, 0.45f);
    f->mot.breathe = 0.6f;
    f->mot.breathe_beats = 64.0f;
    field(p, 3, "CHORUS", -200.0f, -60.0f, 440.0f, 0.2f, 0.7f);
    /* partials, darkness, hollow, shimmer */
    SOUND(p, 0, "ADDITIVE", -200.0f, -60.0f, 42.0f, 12.0f, 1.2f, 0.5f, 0.8f);
    motion(&p->sound[0].mot, G8_MOT_ORBIT, 64.0f, 40.0f, 0.0f);
    /* tone, breath, detune, attack, release, floor */
    SOUND(p, 1, "PAD", -10.0f, -100.0f, 48.0f, 900.0f, 1.0f, 16.0f, -1000.0f, -1000.0f, 0.6f);
    motion(&p->sound[1].mot, G8_MOT_SHUTTLE, 96.0f, 160.0f, 0.75f);   /* Gener8's path: out to the left and back */
    SOUND(p, 2, "PAD", 0.0f, 80.0f, 40.0f, 1300.0f, 0.8f, 12.0f, -1000.0f, -1000.0f, 0.55f);
    motion(&p->sound[2].mot, G8_MOT_DRIFT, 32.0f, 60.0f, 0.0f);
    /* tone, spread, drift, sub */
    SOUND(p, 3, "DRONE", 0.0f, -220.0f, 44.0f, 300.0f, 5.0f, 8.0f, 0.7f);
}

static void ambient(g8_patch *p)
{
    g8_field *f;
    p->seed = 2024u;
    p->tempo = 64.0f;
    p->root = 2;
    p->scale = SC_MAJOR;
    xy(p, 0.5f);
    field(p, 1, "REVERB", 0.0f, 0.0f, 1400.0f, 0.85f, 0.55f);
    field(p, 2, "DELAY", 220.0f, 110.0f, 560.0f, 0.5f, 0.65f);
    field(p, 3, "ARP", 230.0f, 70.0f, 340.0f, 0.4f, 0.6f);
    field(p, 4, "PROB", 230.0f, 70.0f, 240.0f, 0.35f, 0.0f);
    field(p, 5, "DRIFT", -280.0f, 30.0f, 340.0f, 0.0f, 0.2f);
    field(p, 6, "PULSE", 0.0f, -100.0f, 220.0f, 0.06f, 1.0f);
    f = field(p, 7, "FILTER", -60.0f, -220.0f, 300.0f, 0.25f, 0.3f);
    f->mot.breathe = 0.5f;
    f->mot.breathe_beats = 48.0f;
    /* shape, detune, wobble, cutoff, res, env amt, f.decay, f.sus, attack, decay, sustain, release */
    SOUND(p, 0, "SUB", 240.0f, 80.0f, 40.0f, 0.15f, 10.0f, 6.0f, 1100.0f, 0.15f, 1.5f, 1.5f, 0.2f, 0.015f, 2.0f, 0.3f, 4.0f);
    SOUND(p, 1, "SUB", 170.0f, 20.0f, 34.0f, 0.1f, 8.0f, 5.0f, 850.0f, 0.12f, 1.2f, 1.8f, 0.2f, 0.03f, 2.0f, 0.35f, 4.5f);
    SOUND(p, 2, "SUB", -370.0f, 20.0f, 34.0f, 0.0f, 7.0f, 8.0f, 700.0f, 0.1f, 1.0f, 2.0f, 0.5f, 0.6f, 2.0f, 0.7f, 5.0f);
    SOUND(p, 3, "PAD", 0.0f, -100.0f, 54.0f, 900.0f, 0.8f, 14.0f, 4.0f, 9.0f, 0.35f);
    SOUND(p, 4, "DRONE", -60.0f, -220.0f, 46.0f, 450.0f, 7.0f, 10.0f, 0.6f);
    SOUND(p, 5, "SUB", 390.0f, 200.0f, 30.0f, 1.0f, 4.0f, 3.0f, 2200.0f, 0.1f, 1.0f, 0.4f, 0.0f, 0.003f, 1.2f, 0.0f, 3.0f);
}

static void loops(g8_patch *p)
{
    /* Gener8's loops is 900 units wide: drawn in to 0.85 of that, its pan kept */
    p->seed = 2024u;
    p->tempo = 30.0f;
    p->root = 5;
    p->scale = SC_MAJOR;
    xy(p, 0.5f / 0.85f);
    field(p, 1, "SHIMMER", 0.0f, 0.0f, 1600.0f, 0.8f, 0.25f);
    field(p, 2, "DELAY", 0.0f, 40.0f, 1300.0f, 0.0f, 0.45f);
    field(p, 3, "PULSE", -383.0f, 10.0f, 180.0f, 0.08f, 0.643f);
    field(p, 4, "PULSE", -128.0f, 50.0f, 180.0f, 0.08f, 0.786f);
    field(p, 5, "PULSE", 128.0f, 80.0f, 180.0f, 0.08f, 0.929f);
    field(p, 6, "PULSE", 383.0f, -110.0f, 180.0f, 0.08f, 1.0f);
    /* ratio, index, i.decay, i.floor, attack, decay, sustain, release */
    SOUND(p, 0, "FM", -383.0f, 50.0f, 40.0f, 1.0f, 0.9f, 0.8f, 0.1f, 0.01f, 5.0f, 0.2f, 6.0f);
    SOUND(p, 1, "SUB", -128.0f, 90.0f, 38.0f, 0.05f, 8.0f, 5.0f, 700.0f, 0.1f, 1.2f, 3.0f, 0.4f, 0.25f, 3.0f, 0.6f, 7.0f);
    SOUND(p, 2, "FM", 128.0f, 120.0f, 34.0f, 1.0f, 0.9f, 0.8f, 0.1f, 0.01f, 5.0f, 0.2f, 6.0f);
    SOUND(p, 3, "SUB", 383.0f, -70.0f, 44.0f, 0.05f, 8.0f, 5.0f, 700.0f, 0.1f, 1.2f, 3.0f, 0.4f, 0.25f, 3.0f, 0.6f, 7.0f);
    SOUND(p, 4, "ADDITIVE", 0.0f, -190.0f, 36.0f, 8.0f, 2.0f, 0.4f, 0.5f);
}

static void bells(g8_patch *p)
{
    p->seed = 2024u;
    p->tempo = 72.0f;
    p->root = 2;
    p->scale = SC_MAJ_PENT;
    xy(p, 0.5f);
    field(p, 1, "REVERB", 0.0f, 0.0f, 1400.0f, 0.7f, 0.5f);
    field(p, 2, "PULSE", -170.0f, 50.0f, 320.0f, 0.19f, 1.0f);
    field(p, 3, "PROB", -90.0f, -40.0f, 240.0f, 0.5f, 0.0f);
    /* ratio, index, i.decay, i.floor, attack, decay, sustain, release: softer and longer than the first page */
    SOUND(p, 0, "FM", -240.0f, 120.0f, 38.0f, 3.5f, 1.6f, 1.2f, 0.05f, 0.004f, 3.5f, 0.0f, 4.0f);
    SOUND(p, 1, "FM", -120.0f, -10.0f, 36.0f, 1.0f, 1.0f, 0.8f, 0.1f, 0.01f, 2.5f, 0.0f, 3.0f);
    SOUND(p, 2, "FM", -10.0f, -100.0f, 34.0f, 7.0f, 1.0f, 1.5f, 0.05f, 0.004f, 4.0f, 0.0f, 5.0f);
    SOUND(p, 3, "FM", 110.0f, -40.0f, 34.0f, 2.0f, 1.4f, 1.0f, 0.05f, 0.006f, 3.0f, 0.0f, 4.0f);
    SOUND(p, 4, "FM", 0.0f, 70.0f, 32.0f, 0.5f, 1.0f, 1.0f, 0.1f, 0.01f, 3.0f, 0.0f, 4.0f);
    SOUND(p, 5, "DRONE", 60.0f, -200.0f, 40.0f, 400.0f, 6.0f, 8.0f, 0.6f);
}

void g8_preset_load(g8_patch *p, int i)
{
    g8_patch_clear(p);
    switch (i) {
    case G8_PRESET_AMBIENT:
        ambient(p);
        break;
    case G8_PRESET_LOOPS:
        loops(p);
        break;
    case G8_PRESET_BELLS:
        bells(p);
        break;
    default:
        choir(p);
        break;
    }
}

void g8_patch_default(g8_patch *p) { g8_preset_load(p, G8_PRESET_CHOIR); }
