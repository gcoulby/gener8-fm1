/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Host tests of the engine core (core/), compiled natively:
 *   tests/core_test [GOLDEN_FILE] [--update]
 * Checks the maths against libm, the random hash against Gener8's, the FM
 * voice, the page engine (pulse, probability, ripples, keys), sustained
 * sounds, motion, inserts and buses, the master canvas (instruments played by
 * master generators and by each other's ripples, isolated from each other,
 * the shared voice cap), the presets, determinism, and the hash of each render
 * and note log against the golden file.
 *
 * The page tests play a fixture: the first page this firmware played (FM bells
 * on a pulse), cut to the four sounds an instrument holds, so its note log
 * checks the engine's timing over time. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fx.h"
#include "g8math.h"
#include "master.h"
#include "music.h"
#include "page.h"
#include "presets.h"
#include "rand.h"
#include "sounds/fm.h"

static g8_work work;   /* the big buffers, as the firmware keeps them in its pool */

#define SR 44100.0f
#define BLOCK 256u

static int failures;

static void check(int ok, const char *what)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

/* FNV-1a over the bit patterns of the samples */
static uint32_t hash_floats(const float *x, size_t n)
{
    uint32_t h = 0x811c9dc5u;
    size_t i;
    for (i = 0; i < n; i++) {
        uint32_t u;
        int b;
        memcpy(&u, &x[i], 4);
        for (b = 0; b < 4; b++) {
            h ^= (u >> (8 * b)) & 0xFFu;
            h *= 0x01000193u;
        }
    }
    return h;
}

static void test_math(void)
{
    double worst_sin = 0, worst_exp = 0;
    int i;
    printf("maths\n");
    for (i = -4000; i <= 4000; i++) {
        float t = (float)i / 1000.0f;
        double e = fabs((double)g8_sin_turns(t) - sin(2.0 * M_PI * (double)t));
        if (e > worst_sin)
            worst_sin = e;
    }
    for (i = -2000; i <= 2000; i++) {
        float x = (float)i / 100.0f;
        double ref = exp2((double)x);
        double e = fabs((double)g8_exp2(x) - ref) / ref;
        if (e > worst_exp)
            worst_exp = e;
    }
    printf("  sin worst abs error %.2e, exp2 worst rel error %.2e\n", worst_sin, worst_exp);
    check(worst_sin < 1e-5, "sin within 1e-5");
    check(worst_exp < 1e-6, "exp2 within 1e-6 relative");
    {
        double ws = 0, wa = 0;
        for (i = 0; i <= 20000; i++) {
            float x = (float)i * 0.05f, y = (float)(i % 200 - 100) * 0.37f;
            double e = fabs((double)g8_sqrt(x) - sqrt((double)x)) / (sqrt((double)x) + 1e-30);
            if (i && e > ws)
                ws = e;
            e = fabs((double)g8_atan2_turns(y, (float)(i % 173 - 86)) - atan2((double)y, (double)(i % 173 - 86)) / (2 * M_PI));
            if (e > 0.5)
                e = 1.0 - e;
            if (e > wa)
                wa = e;
        }
        printf("  sqrt worst rel error %.2e, atan2 worst error %.2e turns\n", ws, wa);
        check(ws < 1e-6, "sqrt within 1e-6 relative");
        check(wa < 1e-5, "atan2 within 1e-5 turns");
    }
    check(g8_rand_u32(2024, 3, 7, 12345) == 0x98125171u && g8_rand_u32(0, 0, 0, 0) == 0x0eaa7511u,
          "rand matches Gener8's hash chain");
    check(fabs(g8_midi_hz(69.0f) - 440.0f) < 1e-3, "A4 is 440 Hz");
    check(fabs(g8_midi_hz(60.0f) - 261.6256f) < 1e-2, "C4 is 261.63 Hz");
}

/* Renders `seconds` of FM voices on a pool of eight with a script of note events; returns peak and hash. */
typedef struct {
    float at;
    int note;
    float vel;
} event;

static float fm_value[G8_FM_NPARAMS];

static void fm_defaults(void)
{
    int i;
    for (i = 0; i < G8_FM_NPARAMS; i++)
        fm_value[i] = g8_param_value(&g8_sound_fm.params[i], g8_sound_fm.params[i].u_default);
    /* Gener8's defaults exactly, not their knob positions */
    fm_value[G8_FM_RATIO] = 3.5f;
    fm_value[G8_FM_INDEX] = 3.0f;
    fm_value[G8_FM_IDECAY] = 0.6f;
    fm_value[G8_FM_IFLOOR] = 0.05f;
    fm_value[G8_FM_ATTACK] = 0.002f;
    fm_value[G8_FM_DECAY] = 2.5f;
    fm_value[G8_FM_SUSTAIN] = 0.0f;
    fm_value[G8_FM_RELEASE] = 3.0f;
}

static uint32_t render(const event *ev, int nev, float seconds, float *peak, int *active_end, float *out_buf,
                       size_t out_cap)
{
    static g8_pool pool;
    float coef[G8_SOUND_COEFS];
    size_t total = (size_t)(seconds * SR), done = 0;
    int e = 0;
    float buf[BLOCK];
    float pk = 0.0f;
    uint32_t h;
    g8_pool_init(&pool, 8);
    g8_sound_fm.coefs(fm_value, SR, coef);
    while (done < total) {
        uint32_t n = BLOCK, k;
        int i;
        while (e < nev && (size_t)(ev[e].at * SR) <= done) {
            if (ev[e].vel > 0.0f)
                g8_pool_start(&pool, g8_pool_pick(&pool), &g8_sound_fm, coef, SR, 0, (float)ev[e].note, ev[e].vel);
            else
                g8_pool_off(&pool, &g8_sound_fm, 0, (float)ev[e].note);
            e++;
        }
        if (total - done < n)
            n = (uint32_t)(total - done);
        memset(buf, 0, sizeof buf);
        for (i = 0; i < pool.cap; i++)
            if (pool.v[i].stage)
                g8_sound_fm.render(&pool.v[i], coef, buf, 0, n);
        for (k = 0; k < n; k++) {
            float a = fabsf(buf[k]);
            if (a > pk)
                pk = a;
            if (done + k < out_cap)
                out_buf[done + k] = buf[k];
        }
        done += n;
    }
    h = hash_floats(out_buf, total < out_cap ? total : out_cap);
    *peak = pk;
    *active_end = g8_pool_active(&pool);
    return h;
}

#define MAXS (44100 * 12)
static float out_a[MAXS], out_b[MAXS];

typedef struct {
    const char *name;
    uint32_t hash;
} golden_entry;

static golden_entry results[64];
static int nresults;

static void record(const char *name, uint32_t h)
{
    results[nresults].name = name;
    results[nresults].hash = h;
    nresults++;
}

static void test_fm(void)
{
    float pk, pk2;
    int act;
    uint32_t h1, h2;
    static const event one[] = {{0.0f, 60, 1.0f}, {0.5f, 60, 0.0f}};
    static const event chord[] = {{0.0f, 60, 0.8f}, {0.0f, 64, 0.8f}, {0.0f, 67, 0.8f}, {1.0f, 60, 0.0f},
                                  {1.0f, 64, 0.0f}, {1.0f, 67, 0.0f}};
    static const event steal[] = {{0.00f, 60, 1.0f}, {0.01f, 61, 1.0f}, {0.02f, 62, 1.0f}, {0.03f, 63, 1.0f},
                                  {0.04f, 64, 1.0f}, {0.05f, 65, 1.0f}, {0.06f, 66, 1.0f}, {0.07f, 67, 1.0f},
                                  {0.08f, 68, 1.0f}, {0.09f, 69, 1.0f}};
    printf("fm\n");
    fm_defaults();
    h1 = render(one, 2, 8.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.1f && pk < 1.0f, "a note sounds, below full scale");
    check(act == 0, "the voice is free after its release");
    h2 = render(one, 2, 8.0f, &pk2, &act, out_b, MAXS);
    check(h1 == h2 && pk == pk2, "the same render twice is identical");
    record("fm/default/one", h1);

    h1 = render(chord, 6, 6.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.2f, "a chord sounds");
    record("fm/default/chord", h1);

    h1 = render(steal, 10, 0.5f, &pk, &act, out_a, MAXS);
    check(act == 8, "ten notes on eight voices: all eight busy");
    record("fm/default/steal", h1);

    fm_value[G8_FM_RATIO] = 1.0f;
    fm_value[G8_FM_INDEX] = 1.0f;
    fm_value[G8_FM_SUSTAIN] = 0.6f;
    h1 = render(one, 2, 5.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.1f, "soft key with sustain sounds");
    check(act == 0, "sustained voice frees after release");
    record("fm/soft-sustain/one", h1);
}

/* ------------------------------------------------------------------ page --- */

typedef struct {
    int n;
    int per_sound[G8_PAGE_SOUNDS];
    int chained;      /* notes that came through a ripple */
    int max_chain;
    uint32_t hash;    /* FNV-1a over (sample, sound, pitch, velocity x 1000, chain) */
} note_log;

static void hash_u32(uint32_t *h, uint32_t u)
{
    int b;
    for (b = 0; b < 4; b++) {
        *h ^= (u >> (8 * b)) & 0xFFu;
        *h *= 0x01000193u;
    }
}

static void log_note(void *ctx, int sound, uint32_t sample, float pitch, float vel, int chain)
{
    note_log *g = ctx;
    g->n++;
    g->per_sound[sound]++;
    if (chain) {
        g->chained++;
        if (chain > g->max_chain)
            g->max_chain = chain;
    }
    hash_u32(&g->hash, sample);
    hash_u32(&g->hash, (uint32_t)sound);
    hash_u32(&g->hash, (uint32_t)(int32_t)pitch);
    hash_u32(&g->hash, (uint32_t)(vel * 1000.0f + 0.5f));
    hash_u32(&g->hash, (uint32_t)chain);
}

typedef struct {
    float at;         /* seconds */
    int sound;
    float note, vel;  /* vel 0: note-off */
} key_event;

static g8_patch patch;
static g8_page page;
static g8_pool pool;

/* the page alone, on a pool of its own */
static void page_start(void)
{
    g8_work_init(&work);
    g8_fx_silence(&work);
    g8_pool_init(&pool, G8_VOICES);
    g8_page_init(&page, &patch, SR, &pool, 0, &work);
}

/* --------------------------------------------------------------- fixtures --- */

/* the first page: FM sounds round a pulse and a probability, the map's pitch 48..84 (its first four sounds) */
static void m2_page(g8_patch *p)
{
    static const float VOICE[G8_PAGE_SOUNDS][8] = {
        {-1, -1, -1, -1, -1, -1, -1, -1},
        {0.0667f, 0.15f, -1, -1, -1, -1, -1, 0.70f},
        {0.8667f, 0.2f, -1, -1, -1, 0.716f, -1, 0.767f},
        {0.2f, 0.4f, -1, -1, -1, -1, -1, -1},
    };
    static const float POS[G8_PAGE_SOUNDS][2] = {
        {-240.0f, 120.0f}, {-120.0f, -10.0f}, {-10.0f, -100.0f}, {110.0f, -40.0f},
    };
    int i, fm = g8_sound_type_find("FM");
    g8_patch_clear(p);
    p->seed = 2024u;
    p->tempo = 90.0f;
    p->root = 2;
    p->scale = 6;
    g8_patch_field(p, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    g8_patch_field(p, 1, g8_field_type_find("PULSE"), 2, -170.0f, 50.0f);
    g8_patch_field(p, 2, g8_field_type_find("PROB"), 3, -90.0f, -40.0f);
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        g8_patch_sound(p, i, fm, (uint8_t)(101 + i), POS[i][0], POS[i][1], VOICE[i]);
}

/* Renders the patch for `seconds`; the audio hash, peak, the most voices at once and the note log */
static uint32_t render_page(float seconds, const key_event *keys, int nkeys, note_log *g, float *peak, int *most,
                            int running)
{
    size_t total = (size_t)(seconds * SR), done = 0;
    float l[BLOCK], r[BLOCK], pk = 0.0f;
    uint32_t h = 0x811c9dc5u;
    int ki = 0, mv = 0;
    memset(g, 0, sizeof *g);
    g->hash = 0x811c9dc5u;
    page_start();
    page.running = (uint8_t)running;
    page.on_note = log_note;
    page.on_note_ctx = g;
    while (done < total) {
        uint32_t n = BLOCK, k;
        int v;
        while (ki < nkeys && (size_t)(keys[ki].at * SR) <= done) {
            if (keys[ki].vel > 0.0f)
                g8_page_key_on(&page, keys[ki].sound, keys[ki].note, keys[ki].vel);
            else
                g8_page_key_off(&page, keys[ki].sound, keys[ki].note);
            ki++;
        }
        if (total - done < n)
            n = (uint32_t)(total - done);
        g8_page_render(&page, l, r, n);
        for (k = 0; k < n; k++) {
            float a = fabsf(l[k]) > fabsf(r[k]) ? fabsf(l[k]) : fabsf(r[k]);
            if (!(a <= 1.0f))
                pk = 2.0f;   /* NaN or beyond full scale */
            else if (a > pk)
                pk = a;
        }
        h ^= hash_floats(l, n);
        h *= 0x01000193u;
        h ^= hash_floats(r, n);
        h *= 0x01000193u;
        v = g8_page_voices(&page);
        if (v > mv)
            mv = v;
        done += n;
    }
    *peak = pk;
    *most = mv;
    return h;
}

static void test_page(void)
{
    note_log g, g2;
    float pk, pk2;
    int most, most2, i, pulse = g8_field_type_find("PULSE"), prob = g8_field_type_find("PROB");
    uint32_t h1, h2;
    static const key_event key[] = {{0.5f, 3, 62.0f, 0.9f}, {1.0f, 3, 62.0f, 0.0f}};
    printf("page\n");

    m2_page(&patch);
    h1 = render_page(20.0f, 0, 0, &g, &pk, &most, 1);
    h2 = render_page(20.0f, 0, 0, &g2, &pk2, &most2, 1);
    printf("  first page, 20 s: %d notes (%d through ripples, chain up to %d), %d voices at most, peak %.3f\n", g.n,
           g.chained, g.max_chain, most, pk);
    printf("  notes per sound:");
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        printf(" %d", g.per_sound[i]);
    printf("\n");
    check(h1 == h2 && g.hash == g2.hash, "the same patch renders the same twice");
    check(pk > 0.05f && pk <= 1.0f, "it sounds, finite and within full scale");
    check(g.per_sound[0] > 0 && g.per_sound[1] > 0, "the pulse plays the sounds inside it");
    check(g.chained > 0, "ripples play the sounds outside it");
    check(g.max_chain <= G8_MAX_CHAIN, "ripple chains stop at the cap");
    check(most <= G8_VOICES, "voices stay within the cap");
    record("page/default/audio", h1);
    record("page/default/notes", g.hash);

    /* the pulse alone: hits per bar exactly, on a sound with nothing else near */
    m2_page(&patch);
    for (i = 1; i < G8_PAGE_SOUNDS; i++)
        patch.sound[i].type = -1;
    patch.field[2].type = -1;
    render_page(60.0f / 90.0f * 4.0f * 4.0f, 0, 0, &g, &pk, &most, 1);   /* four bars */
    check(g.per_sound[0] == 4 * 5, "pulse 5/16: five notes a bar");
    for (i = 0; i < G8_PAGE_FIELDS; i++)
        if (patch.field[i].type == pulse)
            patch.field[i].hnd[0] = 0.5f;   /* 8 of 16 */
    render_page(60.0f / 90.0f * 4.0f * 4.0f, 0, 0, &g, &pk, &most, 1);
    check(g.per_sound[0] == 4 * 8, "pulse 8/16: eight notes a bar");

    /* probability thins the sound inside it, and not the one outside */
    m2_page(&patch);
    for (i = 2; i < G8_PAGE_SOUNDS; i++)
        patch.sound[i].type = -1;
    render_page(30.0f, 0, 0, &g, &pk, &most, 1);
    patch.field[2].type = -1;
    render_page(30.0f, 0, 0, &g2, &pk, &most, 1);
    printf("  30 s: sound 1 plays %d notes thinned, %d not; sound 0 %d and %d\n", g.per_sound[1], g2.per_sound[1],
           g.per_sound[0], g2.per_sound[0]);
    check(g.per_sound[1] < g2.per_sound[1] * 3 / 4 && g.per_sound[1] > 0, "probability drops some notes inside it");
    check(g.per_sound[0] == g2.per_sound[0], "and none outside it");
    (void)prob;

    /* stopped: nothing plays until a key; the key's note ripples out to its neighbours */
    m2_page(&patch);
    render_page(3.0f, 0, 0, &g, &pk, &most, 0);
    check(g.n == 0 && pk == 0.0f, "stopped, the page is silent");
    h1 = render_page(4.0f, key, 2, &g, &pk, &most, 0);
    printf("  a key on sound 3 while stopped: %d notes, %d through ripples\n", g.n, g.chained);
    check(g.per_sound[3] >= 1 && g.chained > 0, "a key plays its sound and its ripple plays others");
    record("page/stopped/key", h1);
    record("page/stopped/key-notes", g.hash);

    /* moving a sound out of reach stops the ripples reaching it */
    m2_page(&patch);
    patch.sound[2].x = 390.0f;
    patch.sound[2].y = -230.0f;
    render_page(4.0f, key, 2, &g2, &pk, &most, 0);
    check(g2.chained < g.chained, "a sound moved away no longer answers");
}


/* ------------------------------------------------------------ M4 engine --- */

/* the energy of a render of the patch (sum of squares, both channels) from `from` to `to` seconds */
static double energy(float from, float to, int running, note_log *g, int *most)
{
    size_t total = (size_t)(to * SR), start = (size_t)(from * SR), done = 0;
    float l[BLOCK], r[BLOCK];
    double e = 0.0;
    int mv = 0;
    memset(g, 0, sizeof *g);
    g->hash = 0x811c9dc5u;
    page_start();
    page.running = (uint8_t)running;
    page.on_note = log_note;
    page.on_note_ctx = g;
    while (done < total) {
        uint32_t n = BLOCK, k;
        int v;
        g8_page_render(&page, l, r, n);
        if (done >= start)
            for (k = 0; k < n; k++)
                e += (double)l[k] * l[k] + (double)r[k] * r[k];
        v = g8_page_voices(&page);
        if (v > mv)
            mv = v;
        done += n;
    }
    if (most)
        *most = mv;
    return e;
}

static void test_engine(void)
{
    note_log g;
    double e1, e2;
    int most;
    int drone = g8_sound_type_find("DRONE"), pad = g8_sound_type_find("PAD"), fm = g8_sound_type_find("FM");
    printf("sustained sounds, motion, inserts, buses\n");

    /* a drone alone: sounds with no notes at all, fading in, and uses no voice of the pool */
    g8_patch_clear(&patch);
    g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    g8_patch_sound(&patch, 0, drone, 101, 0.0f, -100.0f, 0);
    e1 = energy(0.0f, 1.0f, 1, &g, &most);
    e2 = energy(5.0f, 6.0f, 1, &g, &most);
    printf("  drone: energy in its first second %.3g, its sixth %.3g\n", e1, e2);
    check(e2 > 1.0 && g.n == 0 && most == 0, "a drone sounds on its own, with no notes and no voices");
    check(e1 < e2 * 0.3, "and fades in");
    check(energy(0.0f, 3.0f, 0, &g, &most) == 0.0, "stopped, it is silent");

    /* a pulse on a pad: its notes become accents, still no voices */
    g8_patch_clear(&patch);
    g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    g8_patch_field(&patch, 1, g8_field_type_find("PULSE"), 2, 0.0f, 0.0f);
    g8_patch_sound(&patch, 0, pad, 101, 30.0f, 0.0f, 0);
    e1 = energy(4.0f, 8.0f, 1, &g, &most);
    check(g.n > 0 && most == 0, "notes to a pad accent it, on no voices");
    patch.field[1].type = -1;
    e2 = energy(4.0f, 8.0f, 1, &g, &most);
    printf("  pad: energy with accents %.3g, without %.3g\n", e1, e2);
    check(e1 > e2 * 1.2, "and the accents swell it");

    /* a filter at its lowest closes on a drone at its centre */
    g8_patch_clear(&patch);
    g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    g8_patch_sound(&patch, 0, drone, 101, 0.0f, 0.0f, 0);
    g8_sound_set(&patch.sound[0], 0, 6000.0f);   /* its own tone wide open */
    e1 = energy(5.0f, 7.0f, 1, &g, &most);
    g8_patch_field(&patch, 1, g8_field_type_find("FILTER"), 2, 0.0f, 0.0f)->hnd[0] = 0.0f;
    e2 = energy(5.0f, 7.0f, 1, &g, &most);
    printf("  drone: energy open %.3g, in a closed filter %.3g\n", e1, e2);
    check(e2 < e1 * 0.5, "a filter insert darkens the sound inside it");

    /* motion: an orbit moves a sound round its home, and back after one cycle */
    {
        g8_motion m = {G8_MOT_ORBIT, {0}, 8.0f, 50.0f, 0.0f, 0.0f, 8.0f};
        float x0, y0, x1, y1, x2, y2, sc;
        g8_motion_at(&m, 1, 2, 0, 0.0f, &x0, &y0, &sc);
        g8_motion_at(&m, 1, 2, 2 * G8_PPQ, 0.0f, &x1, &y1, &sc);
        g8_motion_at(&m, 1, 2, 8 * G8_PPQ, 0.0f, &x2, &y2, &sc);
        check(fabsf(x0) < 1e-3f && fabsf(y0 - 50.0f) < 1e-3f && fabsf(x1 - 50.0f) < 1e-2f && fabsf(y1) < 1e-2f &&
                  fabsf(x2 - x0) < 1e-3f && fabsf(y2 - y0) < 1e-3f,
              "an orbit goes round its home once a cycle, clockwise from the top");
        m.type = G8_MOT_DRIFT;
        g8_motion_at(&m, 1, 2, 4 * G8_PPQ, 0.0f, &x1, &y1, &sc);
        g8_motion_at(&m, 1, 2, 4 * G8_PPQ, 0.0f, &x2, &y2, &sc);
        check(x1 == x2 && y1 == y2 && fabsf(x1) <= 50.0f && fabsf(y1) <= 50.0f, "a drift is the same every time");
        m.type = G8_MOT_NONE;
        m.breathe = 0.5f;
        g8_motion_at(&m, 1, 2, 2 * G8_PPQ, 0.0f, &x1, &y1, &sc);
        check(fabsf(sc - 1.5f) < 1e-3f && x1 == 0.0f, "breathing swells the size, in place");
    }
    /* a sound orbiting into a pulse plays only while it is inside */
    g8_patch_clear(&patch);
    patch.tempo = 120.0f;
    g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    g8_patch_field(&patch, 1, g8_field_type_find("PULSE"), 2, 150.0f, 0.0f)->w = 100.0f;
    patch.field[1].h = 100.0f;
    patch.field[1].hnd[0] = 1.0f;   /* every step */
    g8_patch_sound(&patch, 0, fm, 101, 0.0f, 0.0f, 0);
    energy(0.0f, 8.0f, 1, &g, &most);
    check(g.n == 0, "a sound outside a pulse is not played by it");
    patch.sound[0].mot.type = G8_MOT_ORBIT;
    patch.sound[0].mot.beats = 8.0f;
    patch.sound[0].mot.size = 150.0f;
    energy(0.0f, 8.0f, 1, &g, &most);
    printf("  a sound orbiting through a pulse: %d notes in 16 beats\n", g.n);
    check(g.n > 0 && g.n < 64, "moving through it, it plays for a part of each cycle");

    /* buses: a note into a reverb rings on after its voice has ended; into a delay, it repeats */
    {
        static const key_event k[] = {{0.1f, 0, 72.0f, 1.0f}, {0.2f, 0, 72.0f, 0.0f}};
        float fast[8] = {-1, -1, -1, -1, 0.0f, 0.1f, -1, 0.05f};   /* a short note */
        float pk;
        g8_patch_clear(&patch);
        g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
        g8_patch_sound(&patch, 0, fm, 101, 0.0f, 0.0f, fast);
        patch.sound[0].reach = 0.0f;
        render_page(1.5f, k, 2, &g, &pk, &most, 0);
        e1 = energy(1.0f, 1.5f, 0, &g, &most);
        g8_patch_field(&patch, 1, g8_field_type_find("REVERB"), 2, 0.0f, 0.0f);
        render_page(1.5f, k, 2, &g, &pk, &most, 0);
        {
            size_t total = (size_t)(1.5f * SR), done = 0;
            float l[BLOCK], r[BLOCK];
            double tail = 0.0, dry = 0.0;
            int ki = 0, voices_at_end = 1;
            g8_patch_field(&patch, 2, g8_field_type_find("DELAY"), 3, 0.0f, 0.0f);
            for (int pass = 0; pass < 2; pass++) {
                if (pass == 1)
                    patch.field[1].type = patch.field[2].type = -1;
                page_start();
                page.running = 0;
                done = 0;
                ki = 0;
                while (done < total) {
                    uint32_t n = BLOCK, j;
                    while (ki < 2 && (size_t)(k[ki].at * SR) <= done) {
                        if (k[ki].vel > 0.0f)
                            g8_page_key_on(&page, 0, k[ki].note, k[ki].vel);
                        else
                            g8_page_key_off(&page, 0, k[ki].note);
                        ki++;
                    }
                    g8_page_render(&page, l, r, n);
                    if (done >= (size_t)(1.0f * SR))
                        for (j = 0; j < n; j++)
                            *(pass ? &dry : &tail) += (double)l[j] * l[j] + (double)r[j] * r[j];
                    done += n;
                }
                if (pass == 0)
                    voices_at_end = g8_page_voices(&page);
            }
            printf("  a short note, 1 to 1.5 s later: dry %.3g, through reverb and delay %.3g\n", dry, tail);
            check(voices_at_end == 0 && dry < 1e-6 && tail > 1e-3, "the buses ring on after the voice has ended");
        }
        (void)e1;
    }
}

/* ---------------------------------------------------------------- master --- */

static g8_master_patch mpatch;
static g8_master master;

typedef struct {
    note_log inst[G8_INSTRUMENTS];
    uint32_t hash;
    int n;
} master_log;

/* Renders the canvas for `seconds`: the audio hash, the notes of each instrument, peak and the most voices at once;
 * energy (both channels' sum of squares) from `from` seconds on */
static uint32_t render_master(float seconds, master_log *g, float *peak, int *most, int running, float from,
                              double *energy_out)
{
    size_t total = (size_t)(seconds * SR), done = 0;
    float l[BLOCK], r[BLOCK], pk = 0.0f;
    uint32_t h = 0x811c9dc5u;
    double e = 0.0;
    int mv = 0, i;
    memset(g, 0, sizeof *g);
    g8_master_init(&master, &mpatch, SR, &work);
    g8_fx_silence(&work);
    master.running = (uint8_t)running;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g->inst[i].hash = 0x811c9dc5u;
        master.page[i].on_note = log_note;
        master.page[i].on_note_ctx = &g->inst[i];
    }
    while (done < total) {
        uint32_t n = BLOCK, k;
        int v;
        if (total - done < n)
            n = (uint32_t)(total - done);
        g8_master_render(&master, l, r, n);
        for (k = 0; k < n; k++) {
            float a = fabsf(l[k]) > fabsf(r[k]) ? fabsf(l[k]) : fabsf(r[k]);
            if (!(a <= 1.0f))
                pk = 2.0f;
            else if (a > pk)
                pk = a;
            if ((float)done >= from * SR)
                e += (double)l[k] * l[k] + (double)r[k] * r[k];
        }
        h ^= hash_floats(l, n);
        h *= 0x01000193u;
        h ^= hash_floats(r, n);
        h *= 0x01000193u;
        v = g8_pool_active(&master.pool);
        if (v > mv)
            mv = v;
        done += n;
    }
    g->hash = 0x811c9dc5u;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        hash_u32(&g->hash, g->inst[i].hash);
        g->n += g->inst[i].n;
    }
    if (peak)
        *peak = pk;
    if (most)
        *most = mv;
    if (energy_out)
        *energy_out = e;
    return h;
}

/* instrument i at x, y: one FM sound, short, at the centre of its own canvas */
static g8_patch *fm_inst(int i, float x, float y)
{
    static const float SHORT[8] = {-1, -1, -1, -1, 0.0f, 0.15f, -1, 0.1f};
    g8_patch *p = g8_inst_new(&mpatch, i, x, y);
    g8_patch_sound(p, 0, g8_sound_type_find("FM"), 101, 0.0f, 0.0f, SHORT);
    return p;
}

static void test_master(void)
{
    master_log g, g2;
    float pk;
    int most, i, all;
    uint32_t h1, h2;
    double e1, e2;
    int pulse = g8_field_type_find("PULSE"), filter = g8_field_type_find("FILTER"), drone = g8_sound_type_find("DRONE");
    printf("master\n");

    /* a master pulse plays the instrument inside it, and not one outside; nothing ripples (reach 0) */
    g8_master_clear(&mpatch);
    mpatch.tempo = 120.0f;
    g8_master_field(&mpatch, 0, pulse, -300.0f, 0.0f)->hnd[0] = 0.5f;
    fm_inst(0, -300.0f, 0.0f);
    fm_inst(1, 300.0f, 0.0f);
    mpatch.place[0].reach = mpatch.place[1].reach = 0.0f;
    h1 = render_master(3.9f, &g, &pk, &most, 1, 0.0f, 0);   /* two bars, all but their last 0.1 s */
    printf("  a master pulse, two bars: instrument 1 %d notes, instrument 2 %d\n", g.inst[0].n, g.inst[1].n);
    check(g.inst[0].n == 8 * 2 && g.inst[1].n == 0, "a master pulse plays the instrument inside it, 8 of 16 a bar");
    check(pk > 0.05f && pk <= 1.0f, "it sounds, within full scale");
    record("master/pulse/audio", h1);
    record("master/pulse/notes", g.hash);

    /* its ripples on the master play the instrument they reach */
    mpatch.place[0].reach = 12.0f;
    mpatch.place[1].x = -100.0f;
    render_master(4.0f, &g, &pk, &most, 1, 0.0f, 0);
    printf("  instrument 2 within reach: %d notes, %d through ripples\n", g.inst[1].n, g.inst[1].chained);
    check(g.inst[1].n > 0 && g.inst[1].chained == g.inst[1].n, "a master ripple plays the instrument it reaches");
    mpatch.place[1].x = 700.0f;
    render_master(4.0f, &g2, &pk, &most, 1, 0.0f, 0);
    check(g2.inst[1].n == 0, "and not one beyond its reach");

    /* stopped: nothing on the clock, so nothing plays or ripples */
    render_master(3.0f, &g, &pk, &most, 0, 0.0f, 0);
    check(g.n == 0 && pk == 0.0f, "stopped, the canvas is silent");

    /* isolation: a closed filter on one instrument's own canvas leaves another untouched; a master filter darkens
     * the instrument inside it */
    g8_master_clear(&mpatch);
    g8_patch_sound(g8_inst_new(&mpatch, 0, -200.0f, 0.0f), 0, drone, 101, 0.0f, 0.0f, 0);
    g8_sound_set(&mpatch.inst[0].sound[0], 0, 6000.0f);
    h1 = render_master(3.0f, &g, &pk, &most, 1, 2.0f, &e1);
    fm_inst(1, 600.0f, 400.0f);   /* never played */
    mpatch.place[1].reach = 0.0f;
    g8_patch_field(&mpatch.inst[1], 1, filter, 2, 0.0f, 0.0f)->hnd[0] = 0.0f;
    mpatch.inst[1].field[1].w = mpatch.inst[1].field[1].h = 1600.0f;
    h2 = render_master(3.0f, &g, &pk, &most, 1, 2.0f, 0);
    check(h1 == h2, "an instrument's own fields act on it alone");
    g8_master_field(&mpatch, 0, filter, -200.0f, 0.0f)->hnd[0] = 0.0f;
    render_master(3.0f, &g, &pk, &most, 1, 2.0f, &e2);
    printf("  a drone: energy open %.3g, inside a closed master filter %.3g\n", e1, e2);
    check(e2 < e1 * 0.5, "a master filter darkens the instrument inside it");

    /* every instrument slot plays: sixteen instruments under one master pulse, on sixteen voices */
    g8_master_clear(&mpatch);
    mpatch.tempo = 120.0f;
    g8_master_field(&mpatch, 0, pulse, 0.0f, 0.0f)->w = 1600.0f;
    mpatch.field[0].h = 1600.0f;
    mpatch.field[0].hnd[0] = 0.25f;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        fm_inst(i, -300.0f + (float)(i % 4) * 200.0f, -150.0f + (float)(i / 4) * 100.0f);
        mpatch.place[i].reach = 0.0f;
    }
    render_master(4.0f, &g, &pk, &most, 1, 0.0f, 0);
    for (i = 0, all = 1; i < G8_INSTRUMENTS; i++)
        all &= g.inst[i].n > 0;
    printf("  sixteen instruments: %d notes, %d voices at most, peak %.3f\n", g.n, most, pk);
    check(all, "all sixteen instruments play");
    check(most <= G8_MASTER_VOICES && pk <= 1.0f, "within the shared voice cap and full scale");
}

/* every preset that plays itself: it sounds, within full scale, the same every time, and within the voice cap.
 * Init, the blank canvas: one instrument, no fields, silent until played */
static void test_presets(void)
{
    static char names[G8_NPRESETS][2][32];
    int i, live = 0, nf = 0;
    printf("presets\n");
    for (i = 0; i < G8_PRESET_INIT; i++) {
        master_log g, g2;
        float pk, pk2;
        int most, most2, k, chained = 0;
        uint32_t h1, h2;
        g8_preset_load(&mpatch, i);
        h1 = render_master(20.0f, &g, &pk, &most, 1, 0.0f, 0);
        h2 = render_master(20.0f, &g2, &pk2, &most2, 1, 0.0f, 0);
        for (k = 0; k < G8_INSTRUMENTS; k++)
            chained += g.inst[k].chained;
        printf("  %-8s 20 s: %d notes (%d through ripples), %d voices at most, peak %.3f\n", g8_preset_names[i], g.n,
               chained, most, pk);
        check(h1 == h2 && g.hash == g2.hash, "renders the same twice");
        check(pk > 0.05f && pk <= 1.0f, "sounds, finite and within full scale");
        check(most <= G8_MASTER_VOICES, "within the voice cap");
        snprintf(names[i][0], sizeof names[i][0], "preset/%s/audio", g8_preset_names[i]);
        snprintf(names[i][1], sizeof names[i][1], "preset/%s/notes", g8_preset_names[i]);
        record(names[i][0], h1);
        record(names[i][1], g.hash);
    }
    g8_preset_load(&mpatch, G8_PRESET_INIT);
    for (i = 0; i < G8_INSTRUMENTS; i++)
        live += g8_inst_live(&mpatch, i);
    for (i = 0; i < G8_MASTER_FIELDS; i++)
        nf += mpatch.field[i].type >= 0;
    {
        master_log g;
        float pk;
        int most;
        render_master(4.0f, &g, &pk, &most, 1, 0.0f, 0);
        printf("  INIT     one instrument (%d), %d master fields, peak %.4f\n", live, nf, pk);
        check(live == 1 && nf == 0 && g8_inst_live(&mpatch, 0), "INIT is one instrument and no master fields");
        check(g.n == 0 && pk < 1e-6f, "INIT is silent until played");
    }
}

static int compare_golden(const char *path, int update)
{
    FILE *f;
    char line[256];
    int i, bad = 0;
    if (update) {
        f = fopen(path, "w");
        if (!f) {
            perror(path);
            return 1;
        }
        fprintf(f, "# Golden render hashes of the engine core (tests/core_test.c). Rewritten only by\n");
        fprintf(f, "# GOLDEN_UPDATE=1 tests/run_tests.sh, after an intended change of the sound.\n");
        for (i = 0; i < nresults; i++)
            fprintf(f, "%s %08x\n", results[i].name, results[i].hash);
        fclose(f);
        printf("golden: %d hashes written to %s\n", nresults, path);
        return 0;
    }
    f = fopen(path, "r");
    if (!f) {
        printf("golden: %s missing (GOLDEN_UPDATE=1 writes it)\n", path);
        return 1;
    }
    printf("golden\n");
    while (fgets(line, sizeof line, f)) {
        char name[200];
        unsigned h;
        if (line[0] == '#' || sscanf(line, "%199s %x", name, &h) != 2)
            continue;
        for (i = 0; i < nresults; i++)
            if (!strcmp(results[i].name, name))
                break;
        if (i == nresults) {
            printf("  FAIL %s: in the golden file, not rendered\n", name);
            bad++;
        } else if (results[i].hash != h) {
            printf("  FAIL %s: %08x, golden %08x\n", name, results[i].hash, h);
            bad++;
        } else {
            printf("  ok   %s %08x\n", name, h);
        }
    }
    fclose(f);
    return bad;
}

int main(int argc, char **argv)
{
    const char *golden = argc > 1 ? argv[1] : "tests/golden.txt";
    int update = argc > 2 && !strcmp(argv[2], "--update");
    g8_math_init();
    test_math();
    test_fm();
    test_page();
    test_engine();
    test_master();
    test_presets();
    failures += compare_golden(golden, update);
    printf(failures ? "core: %d FAILED\n" : "core: all passed\n", failures);
    return failures != 0;
}
