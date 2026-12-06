/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Host tests of the engine core (core/), compiled natively:
 *   tests/core_test [GOLDEN_FILE] [--update]
 * Checks the maths against libm, the random hash against Gener8's, the FM
 * voice, the page engine (pulse, probability, ripples, keys), the master
 * canvas (pages rippling into each other, the shared voice cap), determinism,
 * and the hash of each render and note log against the golden file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "g8math.h"
#include "master.h"
#include "music.h"
#include "page.h"
#include "rand.h"
#include "sounds/fm.h"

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
                g8_sound_fm.render(&pool.v[i], coef, buf, n);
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

static golden_entry results[32];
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
    g8_page_init(&page, &patch, SR, G8_VOICES);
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

    g8_patch_default(&patch);
    h1 = render_page(20.0f, 0, 0, &g, &pk, &most, 1);
    h2 = render_page(20.0f, 0, 0, &g2, &pk2, &most2, 1);
    printf("  default patch, 20 s: %d notes (%d through ripples, chain up to %d), %d voices at most, peak %.3f\n", g.n,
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
    g8_patch_default(&patch);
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
    g8_patch_default(&patch);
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
    g8_patch_default(&patch);
    render_page(3.0f, 0, 0, &g, &pk, &most, 0);
    check(g.n == 0 && pk == 0.0f, "stopped, the page is silent");
    h1 = render_page(4.0f, key, 2, &g, &pk, &most, 0);
    printf("  a key on sound 3 while stopped: %d notes, %d through ripples\n", g.n, g.chained);
    check(g.per_sound[3] >= 1 && g.chained > 0, "a key plays its sound and its ripple plays others");
    record("page/stopped/key", h1);
    record("page/stopped/key-notes", g.hash);

    /* moving a sound out of reach stops the ripples reaching it */
    g8_patch_default(&patch);
    patch.sound[2].x = 390.0f;
    patch.sound[2].y = -230.0f;
    render_page(4.0f, key, 2, &g2, &pk, &most, 0);
    check(g2.chained < g.chained, "a sound moved away no longer answers");
}


/* ---------------------------------------------------------------- master --- */

static g8_master_patch mpatch;
static g8_master master;

typedef struct {
    note_log page[G8_PAGES];
    uint32_t hash;
    int n;
} master_log;

static uint32_t render_master(float seconds, master_log *g, float *peak, int *most)
{
    size_t total = (size_t)(seconds * SR), done = 0;
    float l[BLOCK], r[BLOCK], pk = 0.0f;
    uint32_t h = 0x811c9dc5u;
    int mv = 0, p;
    memset(g, 0, sizeof *g);
    g8_master_init(&master, &mpatch, SR);
    for (p = 0; p < G8_PAGES; p++) {
        g->page[p].hash = 0x811c9dc5u;
        master.page[p].on_note = log_note;
        master.page[p].on_note_ctx = &g->page[p];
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
    for (p = 0; p < G8_PAGES; p++) {
        hash_u32(&g->hash, g->page[p].hash);
        g->n += g->page[p].n;
    }
    *peak = pk;
    *most = mv;
    return h;
}

static void test_master(void)
{
    master_log g, g2;
    float pk, pk2;
    int most, most2;
    uint32_t h1, h2;
    printf("master\n");
    g8_master_patch_default(&mpatch);
    h1 = render_master(20.0f, &g, &pk, &most);
    h2 = render_master(20.0f, &g2, &pk2, &most2);
    printf("  default, 20 s: notes by page %d %d %d %d; kicks %u %u; %d voices at most; peak %.3f\n", g.page[0].n,
           g.page[1].n, g.page[2].n, g.page[3].n, (unsigned)master.kicks[1], (unsigned)master.kicks[2], most, pk);
    check(h1 == h2 && g.hash == g2.hash, "the same canvas renders the same twice");
    check(pk > 0.05f && pk <= 1.0f, "it sounds, finite and within full scale");
    check(g.page[0].n > 0, "the running page plays on the clock");
    check(g.page[1].n > 0 && g.page[2].n > 0, "listening pages play when ripples from other pages reach them");
    check(g.page[3].n == 0, "a page switched off is silent");
    check(master.kicks[0] == 0, "a running page does not listen");
    check(most <= G8_MASTER_VOICES, "all pages stay within the shared voice cap");
    record("master/default/audio", h1);
    record("master/default/notes", g.hash);

    /* page 2 moved out of everyone's reach: nothing reaches it */
    mpatch.slot[2].x = 390.0f;
    mpatch.slot[2].y = 230.0f;
    mpatch.slot[1].x = -390.0f;
    mpatch.slot[1].y = -230.0f;
    render_master(20.0f, &g2, &pk, &most);
    printf("  page 2 far away: its notes %d (were %d)\n", g2.page[2].n, g.page[2].n);
    check(g2.page[2].n == 0, "a page beyond every reach stays quiet");

    /* stopped: nothing on the clock, so nothing ripples */
    g8_master_patch_default(&mpatch);
    g8_master_init(&master, &mpatch, SR);
    {
        float l[BLOCK], r[BLOCK];
        int i, any = 0;
        master.running = 0;
        for (i = 0; i < 200; i++) {
            uint32_t k;
            g8_master_render(&master, l, r, BLOCK);
            for (k = 0; k < BLOCK; k++)
                any |= l[k] != 0.0f || r[k] != 0.0f;
        }
        check(!any, "stopped, the canvas is silent");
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
    test_master();
    failures += compare_golden(golden, update);
    printf(failures ? "core: %d FAILED\n" : "core: all passed\n", failures);
    return failures != 0;
}
