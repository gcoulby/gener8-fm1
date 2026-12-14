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

/* A voice one type of sound is playing, stolen by another: the new type starts its own state afresh, so what the
 * voice held before (here, garbage) cannot be heard */
static void steal_types_coefs(const g8_sound_type *t, float *coef)
{
    float v[G8_MAX_PARAMS];
    int i;
    for (i = 0; i < t->nparams; i++)
        v[i] = g8_param_value(&t->params[i], t->params[i].u_default);
    t->coefs(v, SR, coef);
}

static void test_steal_types(void)
{
    static g8_pool pl;
    const g8_sound_type *fm = g8_sound_types[g8_sound_type_find("FM")], *sub = g8_sound_types[g8_sound_type_find("SUB")];
    float cf[G8_SOUND_COEFS], cs[G8_SOUND_COEFS], l[BLOCK], r[BLOCK], pk = 0.0f;
    uint32_t h[2];
    int pass, k, b;
    printf("steal across types\n");
    steal_types_coefs(fm, cf);
    steal_types_coefs(sub, cs);
    for (pass = 0; pass < 2; pass++) {
        g8_voice *v;
        g8_pool_init(&pl, 1);
        for (k = 0; k < G8_VOICE_STATE; k++)
            pl.v[0].s[k] = pass ? 1000.0f : 0.0f;
        pl.v[0].kind = pass ? (const void *)sub : 0;   /* as if a SUB had played it before */
        v = g8_pool_pick(&pl);
        g8_pool_start(&pl, v, fm, cf, SR, 0, 60.0f, 1.0f);
        memset(l, 0, sizeof l);
        fm->render(v, cf, l, r, BLOCK);
        v = g8_pool_pick(&pl);   /* the only voice, still sounding: stolen */
        g8_pool_start(&pl, v, sub, cs, SR, 1, 64.0f, 1.0f);
        h[pass] = 0x811c9dc5u;
        for (b = 0; b < 8; b++) {
            memset(l, 0, sizeof l);
            memset(r, 0, sizeof r);
            sub->render(v, cs, l, r, BLOCK);
            for (k = 0; k < (int)BLOCK; k++)
                if (!(fabsf(l[k]) <= 1.0f))
                    pk = 2.0f;
                else if (fabsf(l[k]) > pk)
                    pk = fabsf(l[k]);
            h[pass] ^= hash_floats(l, BLOCK);
            h[pass] *= 0x01000193u;
        }
    }
    check(h[0] == h[1], "a SUB stealing an FM's voice sounds the same whatever the voice held before");
    check(pk > 0.01f && pk <= 1.0f, "and sounds, within full scale");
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

/* The master's buses as a job for another core: a stand-in that runs it the moment it is handed over (before this
 * block's sends exist) renders exactly what running it at the block's end does, so it reads nothing the block makes */
static int fake_cpu2_run(void)
{
    g8_fx_job(&work);
    return 1;
}
static int fake_cpu2_wait(void) { return 0; }

static void test_cpu2_buses(void)
{
    master_log g;
    float pk;
    int most, i;
    uint32_t h[2];
    printf("buses on another core\n");
    for (i = 0; i < 2; i++) {
        work.cpu2_run = i ? fake_cpu2_run : 0;
        work.cpu2_wait = i ? fake_cpu2_wait : 0;
        g8_preset_load(&mpatch, G8_PRESET_AMBIENT);
        h[i] = render_master(10.0f, &g, &pk, &most, 1, 0.0f, 0);
    }
    work.cpu2_run = 0;
    work.cpu2_wait = 0;
    check(h[0] == h[1], "the buses sound the same run on another core as here");
}

/* the CPU governor's limit: a busy preset with only four voices allowed never sounds more, and still plays */
static void test_voice_limit(void)
{
    float l[BLOCK], r[BLOCK], pk = 0.0f;
    int b, most = 0, k;
    printf("voice limit\n");
    g8_preset_load(&mpatch, G8_PRESET_GEARS);
    g8_master_init(&master, &mpatch, SR, &work);
    g8_fx_silence(&work);
    for (b = 0; b < (int)(10.0f * SR / BLOCK); b++) {
        int a;
        g8_pool_limit(&master.pool, b < 300 ? 16 : 4);
        g8_master_render(&master, l, r, BLOCK);
        a = g8_pool_active(&master.pool);
        if (b >= 600 && a > most)   /* a second and more after the limit fell: the old voices have gone */
            most = a;
        for (k = 0; k < (int)BLOCK; k++)
            if (!(fabsf(l[k]) <= 1.0f))
                pk = 2.0f;
            else if (fabsf(l[k]) > pk)
                pk = fabsf(l[k]);
    }
    printf("  GEARS at four voices: %d at most, peak %.3f\n", most, pk);
    check(most <= 4, "the voice limit holds");
    check(pk > 0.05f && pk <= 1.0f, "and it still sounds, within full scale");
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

/* ---------------------------------------------------------------- fields --- */

typedef struct {
    int n, per_sound[G8_PAGE_SOUNDS];
    float lo, hi, sum;   /* pitches */
    uint32_t hash;
} pitch_log;

static void log_pitch(void *ctx, int sound, uint32_t sample, float pitch, float vel, int chain)
{
    pitch_log *g = ctx;
    if (!g->n || pitch < g->lo)
        g->lo = pitch;
    if (!g->n || pitch > g->hi)
        g->hi = pitch;
    g->n++;
    g->per_sound[sound]++;
    g->sum += pitch;
    hash_u32(&g->hash, sample);
    hash_u32(&g->hash, (uint32_t)sound);
    hash_u32(&g->hash, (uint32_t)(int32_t)(pitch * 100.0f));
    hash_u32(&g->hash, (uint32_t)(vel * 1000.0f + 0.5f));
    hash_u32(&g->hash, (uint32_t)chain);
}

/* Renders the patch for `seconds`, logging its notes' pitches; returns the audio's peak (2: NaN or beyond full scale),
 * and the longest glide a voice was given */
static float render_pitches(float seconds, pitch_log *g, uint32_t *glide)
{
    size_t total = (size_t)(seconds * SR), done = 0;
    float l[BLOCK], r[BLOCK], pk = 0.0f;
    memset(g, 0, sizeof *g);
    g->hash = 0x811c9dc5u;
    page_start();
    page.on_note = log_pitch;
    page.on_note_ctx = g;
    if (glide)
        *glide = 0;
    while (done < total) {
        uint32_t k;
        int i;
        g8_page_render(&page, l, r, BLOCK);
        for (k = 0; k < BLOCK; k++) {
            float a = fabsf(l[k]) > fabsf(r[k]) ? fabsf(l[k]) : fabsf(r[k]);
            if (!(a <= 1.0f))
                pk = 2.0f;
            else if (a > pk)
                pk = a;
        }
        for (i = 0; glide && i < pool.cap; i++)
            if (pool.v[i].gl_len > *glide)
                *glide = pool.v[i].gl_len;
        done += BLOCK;
    }
    return pk;
}

/* a page with its map, one field of type t at the centre, and four short sounds inside it (FM and SUB) */
static g8_field *field_page(int t)
{
    static const float SHORT_FM[8] = {-1, -1, -1, -1, 0.0f, 0.15f, -1, 0.1f};
    const g8_field_type *ft = g8_field_types[t];
    int fm = g8_sound_type_find("FM"), sub = g8_sound_type_find("SUB"), i;
    g8_field *f;
    g8_patch_clear(&patch);
    patch.tempo = 100.0f;
    patch.scale = 0;
    patch.root = 0;
    g8_patch_field(&patch, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    f = g8_patch_field(&patch, 1, t, 2, 0.0f, 0.0f);
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        float x, y;
        if (!strcmp(ft->name, "PLINKO")) {   /* pegs down the middle of the board, in the balls' way */
            x = (float)(i % 2 ? 16 : -12);
            y = 60.0f - 50.0f * (float)i;
        } else if (ft->shape == G8_SHAPE_RECT) {
            x = (i % 2 ? 0.25f : -0.3f) * ft->w;
            y = (i < 2 ? 0.25f : -0.2f) * ft->h;
        } else {
            float a = 0.1f + 0.25f * (float)i;
            x = 0.35f * ft->w * 0.5f * g8_sin_turns(a);
            y = 0.35f * ft->w * 0.5f * g8_cos_turns(a);
        }
        if (i % 2)
            g8_patch_sound(&patch, i, sub, (uint8_t)(101 + i), x, y, 0);
        else
            g8_patch_sound(&patch, i, fm, (uint8_t)(101 + i), x, y, SHORT_FM);
        patch.sound[i].size = 24.0f;
        patch.sound[i].reach = 0.0f;   /* no ripples: only the field plays them */
    }
    return f;
}

static void test_fields(void)
{
    char what[96];
    pitch_log g, g2, base;
    int t, i, mbase, pulse = g8_field_type_find("PULSE");
    printf("fields\n");
    check(g8_nfield_types == 49, "49 field types");

    /* every generator plays the sounds inside it, the same every time, within full scale */
    printf("  generators, notes in 20 s:");
    for (t = 0; t < g8_nfield_types; t++) {
        float pk, pk2;
        if (g8_field_types[t]->role != G8_ROLE_GENERATOR)
            continue;
        field_page(t);
        pk = render_pitches(20.0f, &g, 0);
        pk2 = render_pitches(20.0f, &g2, 0);
        printf(" %s %d", g8_field_types[t]->name, g.n);
        snprintf(what, sizeof what, "%s plays, the same twice, within full scale", g8_field_types[t]->name);
        check(g.n > 0 && g.hash == g2.hash && pk == pk2 && pk > 0.0f && pk <= 1.0f, what);
    }
    printf("\n");

    /* the sequencer plays the steps it keeps: one note a loop each, with all but one step a rest */
    {
        int seq = g8_field_type_find("SEQUENCER");
        g8_field *f = field_page(seq);
        for (i = 0; i < G8_STEPS; i++)
            g8_field_steps(f)[i] = i == 3 ? 2 : G8_REST;
        render_pitches(60.0f / 100.0f * 8.0f * 8.0f, &g, 0);   /* 8 loops of 16 8ths */
        check(g.n == 8 * G8_PAGE_SOUNDS, "sequencer: one written step, a note a loop on each sound");
    }

    /* each transformer, over two sounds on a pulse, against the pulse alone */
    field_page(pulse);
    render_pitches(20.0f, &base, 0);
    printf("  transformers, notes in 20 s (the pulse alone %d):", base.n);
    for (t = 0; t < g8_nfield_types; t++) {
        const g8_field_type *ft = g8_field_types[t];
        const char *nm = ft->name;
        uint32_t glide;
        float pk;
        int ok;
        if (ft->role != G8_ROLE_TRANSFORMER)
            continue;
        field_page(pulse);
        g8_patch_field(&patch, 2, t, 3, 0.0f, 0.0f);
        patch.field[2].w = patch.field[2].h = 1000.0f;
        if (!strcmp(nm, "THROTTLE"))   /* a note a bar: the pulse plays five */
            patch.field[2].hnd[0] = 0.0f, patch.field[2].hnd[1] = 1.0f;
        pk = render_pitches(20.0f, &g, &glide);
        render_pitches(20.0f, &g2, 0);
        printf(" %s %d", nm, g.n);
        ok = g.hash == g2.hash && pk > 0.0f && pk <= 1.0f && g.n > 0;
        if (!strcmp(nm, "HARMONY") || !strcmp(nm, "ECHO") || !strcmp(nm, "CANON") || !strcmp(nm, "RATCHET"))
            ok = ok && g.n > base.n * 3 / 2;
        else if (!strcmp(nm, "PROB") || !strcmp(nm, "EVERY NTH") || !strcmp(nm, "THROTTLE"))
            ok = ok && g.n < base.n * 3 / 4;
        else if (!strcmp(nm, "TRANSPOSE"))
            ok = ok && g.n == base.n && g.sum == base.sum + 6.0f * (float)base.n;   /* +6 as made */
        else if (!strcmp(nm, "GLIDE"))
            ok = ok && g.n == base.n && glide > 0;
        else if (strcmp(nm, "RETROGRADE"))   /* the rest move, voice or loosen notes: as many as came in */
            ok = ok && g.n == base.n;
        snprintf(what, sizeof what, "%s: as it should, the same twice, within full scale", nm);
        check(ok, what);
    }
    printf("\n");

    /* a sustained sound's pitch follows a transformer that moves it */
    {
        int drone = g8_sound_type_find("DRONE");
        float before;
        field_page(pulse);
        g8_patch_sound(&patch, 0, drone, 101, 0.0f, 100.0f, 0);
        render_pitches(1.0f, &g, 0);
        before = page.srt[0].mod.pitch;
        g8_patch_field(&patch, 2, g8_field_type_find("TRANSPOSE"), 3, 0.0f, 100.0f);
        render_pitches(1.0f, &g, 0);
        check(page.srt[0].mod.pitch == before + 6.0f, "transpose moves a drone up, as it moves notes");
    }

    /* each map places the sounds inside it: different pitches for different places, all playable */
    for (t = 0; t < g8_nfield_types; t++) {
        const g8_field_type *ft = g8_field_types[t];
        float lo = 1e9f, hi = -1e9f, pk;
        if (ft->role != G8_ROLE_MAP)
            continue;
        field_page(t);
        g8_patch_field(&patch, 2, pulse, 3, 0.0f, 0.0f);
        patch.field[2].w = patch.field[2].h = 1000.0f;
        pk = render_pitches(10.0f, &g, 0);
        for (i = 0; i < G8_PAGE_SOUNDS; i++) {
            lo = page.srt[i].pitch < lo ? page.srt[i].pitch : lo;
            hi = page.srt[i].pitch > hi ? page.srt[i].pitch : hi;
        }
        snprintf(what, sizeof what, "%s places its sounds (pitches %.0f to %.0f), within full scale", ft->name, lo, hi);
        check(g.n > 0 && pk > 0.0f && pk <= 1.0f && g.lo >= 24.0f && g.hi <= 96.0f &&
                  (ft->axis_to[0] != G8_TO_PITCH || hi > lo),
              what);
    }

    /* every generator and transformer on the master plays the instruments inside it; the transformers whichever
     * slot they are in, before or after the generator's */
    printf("  on the master, notes in 12 s:");
    for (t = 0, mbase = 0; t < g8_nfield_types; t++) {
        const g8_field_type *ft = g8_field_types[t];
        const char *nm = ft->name;
        master_log mg, mg2;
        float pk;
        int ok;
        if (ft->role != G8_ROLE_GENERATOR && ft->role != G8_ROLE_TRANSFORMER)
            continue;
        g8_master_clear(&mpatch);
        mpatch.tempo = 100.0f;
        for (i = 0; i < 3; i++)
            fm_inst(i, -60.0f + 60.0f * (float)i, i == 1 ? 40.0f : -30.0f)->sound[0].size = 24.0f;
        for (i = 0; i < G8_INSTRUMENTS; i++)
            mpatch.place[i].reach = 0.0f;
        if (ft->role == G8_ROLE_TRANSFORMER) {
            g8_master_field(&mpatch, 0, pulse, 0.0f, 0.0f);
            mpatch.field[0].w = mpatch.field[0].h = 600.0f;
        }
        g8_master_field(&mpatch, 1, t, 0.0f, 0.0f);
        if (ft->role == G8_ROLE_TRANSFORMER)
            mpatch.field[1].w = mpatch.field[1].h = 600.0f;
        render_master(12.0f, &mg, &pk, 0, 1, 0.0f, 0);
        render_master(12.0f, &mg2, 0, 0, 1, 0.0f, 0);
        printf(" %s %d", nm, mg.n);
        if (t == pulse)
            mbase = mg.n;
        ok = mg.n > 0 && mg.hash == mg2.hash && pk > 0.0f && pk <= 1.0f;
        if (!strcmp(nm, "HARMONY") || !strcmp(nm, "ECHO") || !strcmp(nm, "CANON") || !strcmp(nm, "RATCHET"))
            ok = ok && mg.n > mbase * 3 / 2;
        else if (!strcmp(nm, "PROB") || !strcmp(nm, "EVERY NTH"))
            ok = ok && mg.n < mbase * 3 / 4;
        snprintf(what, sizeof what, "%s on the master plays its instruments, the same twice", nm);
        check(ok, what);
    }
    printf("\n");

    /* fields' own state comes from the work's arena: full, a field rests, and nothing else breaks */
    {
        int flock = g8_field_type_find("FLOCK");
        float pk;
        field_page(flock);
        for (i = 2; i < G8_PAGE_FIELDS; i++)
            g8_patch_field(&patch, i, flock, (uint8_t)(1 + i), 0.0f, 0.0f);
        pk = render_pitches(10.0f, &g, 0);
        check(g.n > 0 && pk <= 1.0f, "five flocks on one page: those with room play");
    }
}

int main(int argc, char **argv)
{
    const char *golden = argc > 1 ? argv[1] : "tests/golden.txt";
    int update = argc > 2 && !strcmp(argv[2], "--update");
    g8_math_init();
    test_math();
    test_fm();
    test_steal_types();
    test_page();
    test_engine();
    test_master();
    test_presets();
    test_voice_limit();
    test_cpu2_buses();
    test_fields();
    failures += compare_golden(golden, update);
    printf(failures ? "core: %d FAILED\n" : "core: all passed\n", failures);
    return failures != 0;
}
