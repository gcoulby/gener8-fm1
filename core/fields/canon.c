/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Transformers that answer a melody with itself: canon (a round), mirror
 * (upside down), echo (repeats) and retrograde (backwards). Their repeats are
 * notes, so later transformers and the sound's ripples treat them like any
 * other. As Gener8's src/core/fields/canon.ts (MIT, Copyright (c) 2026 Graham
 * Coulby). */
#include "field.h"
#include "rand.h"

static void list_text(const char *const *names, int n, float h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, names[g8_pick(h, n)]);
}

static void share_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)g8_round(h[1] * 100.0f), b);
    g8_text_cat(b, "%");
}

/* whether this note is one of the share (scaled by depth) a transformer moves */
static int chosen(const g8_field_ctx *c, const g8_event *e, float share)
{
    return g8_rand01(c->seed, c->id, g8_sound_stream(e->sound), g8_event_moment(e)) < share;
}

/* ---------------------------------------------------------------- canon --- */
/* Each note comes back later, moved through the key by an interval and softer each time: one repeat at the edge,
 * three at the centre */

static const float CANON_BEATS[6] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 8.0f};
static const char *const CANON_BEAT_TEXT[6] = {"1/8", "1/4", "1/2", "3/4", "1 BAR", "2 BARS"};
static const int8_t CANON_STEPS[7] = {-7, -3, 0, 2, 3, 4, 7};
static const char *const CANON_STEP_TEXT[7] = {"OCT DOWN", "4TH DOWN", "UNISON", "3RD UP", "4TH UP", "5TH UP", "OCT UP"};

static void canon_delay_text(const float *h, char *b) { list_text(CANON_BEAT_TEXT, 6, h[0], b); }
static void canon_step_text(const float *h, char *b) { list_text(CANON_STEP_TEXT, 7, h[1], b); }

static void canon(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    float gap = CANON_BEATS[g8_pick(c->h[0], 6)] * (float)G8_PPQ, vel = e->vel;
    int step = CANON_STEPS[g8_pick(c->h[1], 7)], voices = 1 + g8_round(depth * 2.0f), v;
    int32_t idx = g8_nearest_index(e->pitch, c->key, c->sc);
    g8_out_push(o, e);
    for (v = 1; v <= voices; v++) {
        g8_event x = *e;
        vel *= 0.7f;
        g8_event_later(&x, (float)v * gap);
        x.pitch = g8_fold((float)g8_index_midi(idx + v * step, c->key, c->sc));
        x.vel = vel;
        g8_out_push(o, &x);
    }
}

const g8_field_type g8_field_canon = {
    .name = "CANON", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"DELAY", 0.4f, canon_delay_text}, {"INTERVAL", 0.83f, canon_step_text}},
    .transform = canon,
};

/* --------------------------------------------------------------- mirror --- */
/* Turns melodies upside down round an axis, staying in key: a note n steps above it comes out n steps below. A share
 * of notes is flipped, more the deeper a sound sits; a sustained sound flips once that share passes half. */

static int32_t axis_index(const g8_field_ctx *c)
{
    int32_t i = g8_nearest_index(36.0f + c->h[0] * 48.0f, c->key, c->sc);
    return g8_nearest_index((float)g8_index_midi(i, c->key, c->sc), c->key, c->sc);
}

static float flip(const g8_field_ctx *c, float pitch)
{
    return g8_fold((float)g8_index_midi(2 * axis_index(c) - g8_nearest_index(pitch, c->key, c->sc), c->key, c->sc));
}

static void axis_text(const float *h, char *b)
{
    int32_t m = g8_round(36.0f + h[0] * 48.0f);
    char *p;
    b[0] = 0;
    g8_text_cat(b, "ROUND ");
    g8_text_cat(b, g8_note_names[m % 12]);
    for (p = b; *p; p++)
        ;
    g8_text_uint((uint32_t)(m / 12 - 1), p);
}

static void mirror(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    if (chosen(c, e, c->h[1] * depth))
        x.pitch = flip(c, x.pitch);
    g8_out_push(o, &x);
}

static float mirror_pitch(const g8_field_ctx *c, float pitch, float depth)
{
    return c->h[1] * depth > 0.5f ? flip(c, pitch) : pitch;
}

const g8_field_type g8_field_mirror = {
    .name = "MIRROR", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"AXIS", 0.5f, axis_text}, {"SHARE", 1.0f, share_text}},
    .transform = mirror, .transform_pitch = mirror_pitch,
};

/* ----------------------------------------------------------------- echo --- */
/* Each note repeats at the same pitch, fading by `decay` each time until it is too quiet to hear: two repeats at the
 * edge, six at the centre */

static const float ECHO_BEATS[6] = {0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
static const char *const ECHO_TEXT[6] = {"1/16", "1/8", "3/16", "1/4", "3/8", "1/2"};

static float echo_keep(const float *h) { return 0.3f + h[1] * 0.55f; }

static void gap_text(const float *h, char *b) { list_text(ECHO_TEXT, 6, h[0], b); }

static void decay_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)g8_round(echo_keep(h) * 100.0f), b);
    g8_text_cat(b, "% EACH");
}

static void echo(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    float gap = ECHO_BEATS[g8_pick(c->h[0], 6)] * (float)G8_PPQ, keep = echo_keep(c->h), vel = e->vel;
    float d = g8_event_ticks(c, e);
    int repeats = 2 + g8_round(depth * 4.0f), v;
    g8_out_push(o, e);
    for (v = 1; v <= repeats; v++) {
        g8_event x = *e;
        vel *= keep;
        if (vel < 0.05f)
            break;
        g8_event_later(&x, (float)v * gap);
        x.vel = vel;
        g8_event_set_ticks(c, &x, d < gap * 0.9f ? d : gap * 0.9f);
        g8_out_push(o, &x);
    }
}

const g8_field_type g8_field_echo = {
    .name = "ECHO", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"GAP", 0.6f, gap_text}, {"DECAY", 0.5f, decay_text}},
    .transform = echo,
};

/* ----------------------------------------------------------- retrograde --- */
/* Plays each window backwards in the next one: a note at t in window k ends where it started, mirrored, in window
 * k + 1 (2 (k + 1) W - t - its length). A share of notes (scaled by depth) is moved; the rest play as they come. A
 * note can wait up to two windows, so with many notes some find the queue full and are lost. */

static const uint8_t RETRO_BEATS[4] = {2, 4, 8, 16};
static const char *const RETRO_TEXT[4] = {"1/2 BAR", "1 BAR", "2 BARS", "4 BARS"};

static void window_text(const float *h, char *b) { list_text(RETRO_TEXT, 4, h[0], b); }

static void retrograde(const g8_field_ctx *c, const g8_event *e, float depth, g8_out *o)
{
    g8_event x = *e;
    if (chosen(c, e, c->h[1] * depth)) {
        uint32_t w = RETRO_BEATS[g8_pick(c->h[0], 4)] * G8_PPQ, k = e->tick / w;
        float later = 2.0f * (float)((k + 1u) * w - e->tick) - 2.0f * e->tfrac - g8_event_ticks(c, e);
        if (later > 0.0f)
            g8_event_later(&x, later);
    }
    g8_out_push(o, &x);
}

const g8_field_type g8_field_retrograde = {
    .name = "RETROGRADE", .role = G8_ROLE_TRANSFORMER, .shape = G8_SHAPE_CIRCLE, .w = 260.0f, .h = 260.0f,
    .nhandles = 2, .handle = {{"WINDOW", 0.33f, window_text}, {"SHARE", 1.0f, share_text}},
    .transform = retrograde,
};
