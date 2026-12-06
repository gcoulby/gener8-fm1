/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Host tests of the engine core (core/), compiled natively:
 *   tests/core_test [GOLDEN_FILE] [--update]
 * Checks the maths against libm, the FM voice's behaviour, determinism, and
 * the hash of each render against the golden file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fm.h"
#include "g8math.h"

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
    check(fabs(g8_midi_hz(69.0f) - 440.0f) < 1e-3, "A4 is 440 Hz");
    check(fabs(g8_midi_hz(60.0f) - 261.6256f) < 1e-2, "C4 is 261.63 Hz");
}

/* Renders `seconds` with a script of note events; returns peak and hash. */
typedef struct {
    float at;
    int note;
    float vel;
} event;

static uint32_t render(const g8_fm_params *p, const event *ev, int nev, float seconds, float *peak, int *active_end,
                       float *out_buf, size_t out_cap)
{
    static g8_fm s;
    size_t total = (size_t)(seconds * SR), done = 0;
    int e = 0;
    float buf[BLOCK];
    float pk = 0.0f;
    uint32_t h;
    g8_fm_init(&s, SR);
    while (done < total) {
        uint32_t n = BLOCK, k;
        while (e < nev && (size_t)(ev[e].at * SR) <= done) {
            if (ev[e].vel > 0.0f)
                g8_fm_note_on(&s, ev[e].note, ev[e].vel);
            else
                g8_fm_note_off(&s, ev[e].note);
            e++;
        }
        if (total - done < n)
            n = (uint32_t)(total - done);
        memset(buf, 0, sizeof buf);
        g8_fm_render(&s, p, buf, n);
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
    *active_end = g8_fm_active(&s);
    return h;
}

#define MAXS (44100 * 12)
static float out_a[MAXS], out_b[MAXS];

typedef struct {
    const char *name;
    uint32_t hash;
} golden_entry;

static golden_entry results[16];
static int nresults;

static void record(const char *name, uint32_t h)
{
    results[nresults].name = name;
    results[nresults].hash = h;
    nresults++;
}

static void test_fm(void)
{
    g8_fm_params p;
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
    g8_fm_defaults(&p);
    h1 = render(&p, one, 2, 8.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.1f && pk < 1.0f, "a note sounds, below full scale");
    check(act == 0, "the voice is free after its release");
    h2 = render(&p, one, 2, 8.0f, &pk2, &act, out_b, MAXS);
    check(h1 == h2 && pk == pk2, "the same render twice is identical");
    record("fm/default/one", h1);

    h1 = render(&p, chord, 6, 6.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.2f, "a chord sounds");
    record("fm/default/chord", h1);

    h1 = render(&p, steal, 10, 0.5f, &pk, &act, out_a, MAXS);
    check(act == G8_FM_VOICES, "ten notes on eight voices: all eight busy");
    record("fm/default/steal", h1);

    p.v[G8_FM_RATIO] = 1.0f;
    p.v[G8_FM_INDEX] = 1.0f;
    p.v[G8_FM_SUSTAIN] = 0.6f;
    h1 = render(&p, one, 2, 5.0f, &pk, &act, out_a, MAXS);
    check(pk > 0.1f, "soft key with sustain sounds");
    check(act == 0, "sustained voice frees after release");
    record("fm/soft-sustain/one", h1);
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
    failures += compare_golden(golden, update);
    printf(failures ? "core: %d FAILED\n" : "core: all passed\n", failures);
    return failures != 0;
}
