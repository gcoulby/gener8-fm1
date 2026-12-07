/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "presets.h"
#include "music.h"

const char *const g8_preset_names[G8_NPRESETS] = {"CHOIR", "AMBIENT", "LOOPS", "BELLS", "INIT"};

enum { SC_MAJOR = 0, SC_LYDIAN = 1, SC_MAJ_PENT = 6 };

/* An instrument being laid out: positions are given where they sit in Gener8's patch, and land on its own canvas
 * relative to its place */
typedef struct {
    g8_patch *p;
    float cx, cy;
} inst_b;

static void handles(g8_field *f, float w, float h0, float h1)
{
    if (!f)
        return;
    if (w > 0.0f)
        f->w = f->h = w;
    f->hnd[0] = h0;
    f->hnd[1] = h1;
}

static g8_field *master_field(g8_master_patch *mp, int i, const char *type, float x, float y, float w, float h0, float h1)
{
    g8_field *f = g8_master_field(mp, i, g8_field_type_find(type), x, y);
    handles(f, w, h0, h1);
    return f;
}

/* Instrument i at x, y of the patch, size its level; its map moved down by y so a sound at the patch's y keeps
 * that pitch */
static inst_b inst(g8_master_patch *mp, int i, float x, float y, float size)
{
    inst_b b;
    b.p = g8_inst_new(mp, i, x, y);
    b.cx = x;
    b.cy = y;
    mp->place[i].size = size;
    b.p->field[0].y = -y;
    return b;
}

static g8_field *field(inst_b *b, int i, const char *type, float x, float y, float w, float h0, float h1)
{
    g8_field *f = g8_patch_field(b->p, i, g8_field_type_find(type), (uint8_t)(1 + i), x - b->cx, y - b->cy);
    handles(f, w, h0, h1);
    return f;
}

/* a sound and its values, in its own units, in parameter order; a value below -999 keeps the default */
static g8_sound *sound(inst_b *b, int i, const char *type, float x, float y, float size, const float *v, int nv)
{
    g8_sound *s = g8_patch_sound(b->p, i, g8_sound_type_find(type), (uint8_t)(101 + i), x - b->cx, y - b->cy, 0);
    int k;
    if (!s)
        return 0;
    s->size = size;
    for (k = 0; k < nv; k++)
        if (v[k] > -999.0f)
            g8_sound_set(s, k, v[k]);
    return s;
}

#define SOUND(b, i, type, x, y, size, ...)                                                                     \
    do {                                                                                                       \
        static const float V_[] = {__VA_ARGS__};                                                               \
        sound(b, i, type, x, y, size, V_, (int)(sizeof V_ / sizeof V_[0]));                                    \
    } while (0)

static void motion(g8_motion *m, int type, float beats, float size, float shape)
{
    m->type = (uint8_t)type;
    m->beats = beats;
    m->size = size;
    m->shape = shape;
}

static void choir(g8_master_patch *mp)
{
    g8_field *f;
    inst_b b;
    mp->seed = 808u;
    mp->tempo = 50.0f;
    mp->root = 2;
    mp->scale = SC_LYDIAN;
    master_field(mp, 0, "SHIMMER", 0.0f, 0.0f, 1400.0f, 0.85f, 0.45f);
    f = master_field(mp, 1, "FILTER", 0.0f, 0.0f, 400.0f, 0.2f, 0.45f);
    f->mot.breathe = 0.6f;
    f->mot.breathe_beats = 64.0f;
    master_field(mp, 2, "CHORUS", -200.0f, -60.0f, 440.0f, 0.2f, 0.7f);
    /* the sounds that move through pitch move on their own canvas too, as they do in Gener8's patch; on the
     * master they move through the effects and across the stereo field */
    b = inst(mp, 0, -200.0f, -60.0f, 42.0f);
    /* partials, darkness, hollow, shimmer */
    SOUND(&b, 0, "ADDITIVE", -200.0f, -60.0f, 48.0f, 12.0f, 1.2f, 0.5f, 0.8f);
    motion(&mp->place[0].mot, G8_MOT_ORBIT, 64.0f, 40.0f, 0.0f);
    motion(&b.p->sound[0].mot, G8_MOT_ORBIT, 64.0f, 40.0f, 0.0f);
    b = inst(mp, 1, -10.0f, -100.0f, 48.0f);
    /* tone, breath, detune, attack, release, floor */
    SOUND(&b, 0, "PAD", -10.0f, -100.0f, 48.0f, 900.0f, 1.0f, 16.0f, -1000.0f, -1000.0f, 0.6f);
    motion(&mp->place[1].mot, G8_MOT_SHUTTLE, 96.0f, 160.0f, 0.75f);   /* Gener8's path: out to the left and back */
    b = inst(mp, 2, 0.0f, 80.0f, 40.0f);
    SOUND(&b, 0, "PAD", 0.0f, 80.0f, 48.0f, 1300.0f, 0.8f, 12.0f, -1000.0f, -1000.0f, 0.55f);
    motion(&mp->place[2].mot, G8_MOT_DRIFT, 32.0f, 60.0f, 0.0f);
    motion(&b.p->sound[0].mot, G8_MOT_DRIFT, 32.0f, 60.0f, 0.0f);
    b = inst(mp, 3, 0.0f, -220.0f, 44.0f);
    /* tone, spread, drift, sub */
    SOUND(&b, 0, "DRONE", 0.0f, -220.0f, 48.0f, 300.0f, 5.0f, 8.0f, 0.7f);
}

static void ambient(g8_master_patch *mp)
{
    g8_field *f;
    inst_b b;
    mp->seed = 2024u;
    mp->tempo = 64.0f;
    mp->root = 2;
    mp->scale = SC_MAJOR;
    master_field(mp, 0, "REVERB", 0.0f, 0.0f, 1400.0f, 0.85f, 0.55f);
    master_field(mp, 1, "DELAY", 220.0f, 110.0f, 560.0f, 0.5f, 0.65f);
    /* two plucks on an arp, thinned */
    b = inst(mp, 0, 205.0f, 50.0f, 48.0f);
    field(&b, 1, "ARP", 230.0f, 70.0f, 340.0f, 0.4f, 0.6f);
    field(&b, 2, "PROB", 230.0f, 70.0f, 240.0f, 0.35f, 0.0f);
    /* shape, detune, wobble, cutoff, res, env amt, f.decay, f.sus, attack, decay, sustain, release */
    SOUND(&b, 0, "SUB", 240.0f, 80.0f, 40.0f, 0.15f, 10.0f, 6.0f, 1100.0f, 0.15f, 1.5f, 1.5f, 0.2f, 0.015f, 2.0f, 0.3f, 4.0f);
    SOUND(&b, 1, "SUB", 170.0f, 20.0f, 34.0f, 0.1f, 8.0f, 5.0f, 850.0f, 0.12f, 1.2f, 1.8f, 0.2f, 0.03f, 2.0f, 0.35f, 4.5f);
    /* a slow line wandering on a drift */
    b = inst(mp, 1, -370.0f, 20.0f, 34.0f);
    field(&b, 1, "DRIFT", -280.0f, 30.0f, 340.0f, 0.0f, 0.2f);
    SOUND(&b, 0, "SUB", -370.0f, 20.0f, 48.0f, 0.0f, 7.0f, 8.0f, 700.0f, 0.1f, 1.0f, 2.0f, 0.5f, 0.6f, 2.0f, 0.7f, 5.0f);
    /* a pad, swelled on a slow pulse */
    b = inst(mp, 2, 0.0f, -100.0f, 54.0f);
    field(&b, 1, "PULSE", 0.0f, -100.0f, 220.0f, 0.06f, 1.0f);
    SOUND(&b, 0, "PAD", 0.0f, -100.0f, 48.0f, 900.0f, 0.8f, 14.0f, 4.0f, 9.0f, 0.35f);
    /* the drone, in its own breathing filter */
    b = inst(mp, 3, -60.0f, -220.0f, 46.0f);
    f = field(&b, 1, "FILTER", -60.0f, -220.0f, 300.0f, 0.25f, 0.3f);
    f->mot.breathe = 0.5f;
    f->mot.breathe_beats = 48.0f;
    SOUND(&b, 0, "DRONE", -60.0f, -220.0f, 48.0f, 450.0f, 7.0f, 10.0f, 0.6f);
    /* a bright pluck high up, played only by the others' ripples */
    b = inst(mp, 4, 390.0f, 200.0f, 30.0f);
    SOUND(&b, 0, "SUB", 390.0f, 200.0f, 48.0f, 1.0f, 4.0f, 3.0f, 2200.0f, 0.1f, 1.0f, 0.4f, 0.0f, 0.003f, 1.2f, 0.0f, 3.0f);
}

static void loops(g8_master_patch *mp)
{
    static const float X[4] = {-383.0f, -128.0f, 128.0f, 383.0f}, Y[4] = {50.0f, 90.0f, 120.0f, -70.0f};
    static const float LOOP[4] = {0.643f, 0.786f, 0.929f, 1.0f};
    inst_b b;
    int i;
    mp->seed = 2024u;
    mp->tempo = 30.0f;
    mp->root = 5;
    mp->scale = SC_MAJOR;
    master_field(mp, 0, "SHIMMER", 0.0f, 0.0f, 1600.0f, 0.8f, 0.25f);
    master_field(mp, 1, "DELAY", 0.0f, 40.0f, 1300.0f, 0.0f, 0.45f);
    /* four loops of different lengths, each a sound on its own pulse just below it */
    for (i = 0; i < 4; i++) {
        b = inst(mp, i, X[i], Y[i], i & 1 ? (i == 1 ? 38.0f : 44.0f) : (i == 0 ? 40.0f : 34.0f));
        field(&b, 1, "PULSE", X[i], Y[i] - 40.0f, 180.0f, 0.08f, LOOP[i]);
        if (i & 1)
            SOUND(&b, 0, "SUB", X[i], Y[i], 48.0f, 0.05f, 8.0f, 5.0f, 700.0f, 0.1f, 1.2f, 3.0f, 0.4f, 0.25f, 3.0f, 0.6f, 7.0f);
        else   /* ratio, index, i.decay, i.floor, attack, decay, sustain, release */
            SOUND(&b, 0, "FM", X[i], Y[i], 48.0f, 1.0f, 0.9f, 0.8f, 0.1f, 0.01f, 5.0f, 0.2f, 6.0f);
    }
    b = inst(mp, 4, 0.0f, -190.0f, 36.0f);
    SOUND(&b, 0, "ADDITIVE", 0.0f, -190.0f, 48.0f, 8.0f, 2.0f, 0.4f, 0.5f);
}

static void bells(g8_master_patch *mp)
{
    static const float X[3] = {-10.0f, 110.0f, 0.0f}, Y[3] = {-100.0f, -40.0f, 70.0f}, SIZE[3] = {34.0f, 34.0f, 32.0f};
    inst_b b;
    int i;
    mp->seed = 2024u;
    mp->tempo = 72.0f;
    mp->root = 2;
    mp->scale = SC_MAJ_PENT;
    master_field(mp, 0, "REVERB", 0.0f, 0.0f, 1400.0f, 0.7f, 0.5f);
    /* two bells on a pulse, thinned; their ripples ring the others */
    b = inst(mp, 0, -180.0f, 55.0f, 48.0f);
    field(&b, 1, "PULSE", -170.0f, 50.0f, 320.0f, 0.19f, 1.0f);
    field(&b, 2, "PROB", -90.0f, -40.0f, 240.0f, 0.5f, 0.0f);
    /* ratio, index, i.decay, i.floor, attack, decay, sustain, release: softer and longer than the first page */
    SOUND(&b, 0, "FM", -240.0f, 120.0f, 38.0f, 3.5f, 1.6f, 1.2f, 0.05f, 0.004f, 3.5f, 0.0f, 4.0f);
    SOUND(&b, 1, "FM", -120.0f, -10.0f, 36.0f, 1.0f, 1.0f, 0.8f, 0.1f, 0.01f, 2.5f, 0.0f, 3.0f);
    for (i = 0; i < 3; i++) {
        b = inst(mp, 1 + i, X[i], Y[i], SIZE[i]);
        if (i == 0)
            SOUND(&b, 0, "FM", X[i], Y[i], 48.0f, 7.0f, 1.0f, 1.5f, 0.05f, 0.004f, 4.0f, 0.0f, 5.0f);
        else if (i == 1)
            SOUND(&b, 0, "FM", X[i], Y[i], 48.0f, 2.0f, 1.4f, 1.0f, 0.05f, 0.006f, 3.0f, 0.0f, 4.0f);
        else
            SOUND(&b, 0, "FM", X[i], Y[i], 48.0f, 0.5f, 1.0f, 1.0f, 0.1f, 0.01f, 3.0f, 0.0f, 4.0f);
    }
    b = inst(mp, 4, 60.0f, -200.0f, 40.0f);
    SOUND(&b, 0, "DRONE", 60.0f, -200.0f, 48.0f, 400.0f, 6.0f, 8.0f, 0.6f);
}

/* one FM instrument in the middle of the master, its map and its sound at its centre */
static void init(g8_master_patch *mp)
{
    g8_patch *p = g8_inst_new(mp, 0, 0.0f, 0.0f);
    g8_patch_sound(p, 0, g8_sound_type_find("FM"), 101, 0.0f, 0.0f, 0);
    mp->tempo = 100.0f;
    mp->root = 0;
}

void g8_preset_load(g8_master_patch *mp, int i)
{
    g8_master_clear(mp);
    switch (i) {
    case G8_PRESET_AMBIENT:
        ambient(mp);
        break;
    case G8_PRESET_LOOPS:
        loops(mp);
        break;
    case G8_PRESET_BELLS:
        bells(mp);
        break;
    case G8_PRESET_INIT:
        init(mp);
        break;
    default:
        choir(mp);
        break;
    }
}
