/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* GENER8-FM1: Gener8 on the FM-1. Fields and sounds on a small canvas,
 * edited with the encoders: SELECT picks an object, K1..K4 turn the four
 * values the knob page shows, and the buttons pick the layer (role) or page of
 * knobs. LFO moves things, REC changes what an object is, PRESET loads a
 * preset page. GLO opens the master canvas, where the pages sit and ripple
 * into each other; ALGORITHM picks the page. The engine is core/ (master.c,
 * page.c, fx.c), compiled apart; this file is the screen, the controls and the
 * audio interrupt's glue. Part of fm1-base's
 * unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c
 * and announce.c are in scope. */
#include "field.h"
#include "fields/pulse.h"
#include "fx.h"
#include "g8math.h"
#include "master.h"
#include "motion.h"
#include "music.h"
#include "page.h"
#include "presets.h"
#include "sound.h"

/* ------------------------------------------------------------- colours --- */
/* Gener8's (src/ui/theme.ts): the background, the ink, and one colour per role */
#define C_BG RGB(11, 11, 14)
#define C_INK RGB(233, 228, 218)
#define C_INK_DIM RGB(110, 107, 102)
#define C_FAINT RGB(32, 32, 37)
#define C_GEN RGB(240, 168, 48)
#define C_TRANS RGB(60, 200, 180)
#define C_FX RGB(154, 124, 240)
#define C_MAP RGB(150, 176, 204)
#define C_WARN RGB(255, 96, 80)

static const uint16_t ROLE_COLOUR[G8_NROLES] = {C_GEN, C_TRANS, C_FX, C_MAP};

/* each sound its own hue, so the eye can follow which one played and where its ripple goes */
static const uint16_t SOUND_COLOUR[G8_PAGE_SOUNDS] = {
    RGB(243, 233, 216), RGB(255, 122, 102), RGB(98, 176, 255),
    RGB(170, 222, 92),  RGB(238, 120, 200), RGB(250, 236, 120),
};

/* ------------------------------------------------------- knob pages --- */
/* A knob page is a layer of the page (one role) or a set of values. The
 * buttons on the right pick the layer: SEL the map and key, ENV a sound's
 * envelope, LFO motion (again: breathing), FX the effects. HOME places things,
 * EDIT turns the selected object's own values (again: its next four), ARP and
 * SEQ go to the generators and transformers. REC changes the selected slot's
 * type, empty slots included. GLO goes up to the master canvas (the pages'
 * places, reach and mode), and pressed again to the global values (tempo,
 * seed). */
enum { M_PLACE, M_EDIT, M_ENV, M_GEN, M_TRANS, M_MAP, M_LFO, M_BREATHE, M_FX, M_MASTER, M_GLOBAL, M_TYPE, NMODES };
#define MASTER_VIEW (set.mode == M_MASTER || set.mode == M_GLOBAL)

static const struct {
    const char *name;
    uint8_t button;
} MODE[NMODES] = {
    [M_PLACE] = {"PLACE", B_HOME}, [M_EDIT] = {"EDIT", B_EDIT},  [M_ENV] = {"ENVELOPE", B_ENV},
    [M_GEN] = {"GENERATORS", B_ARP}, [M_TRANS] = {"TRANSFORM", B_SEQ}, [M_MAP] = {"MAP + KEY", B_SEL},
    [M_LFO] = {"MOTION", B_LFO},   [M_BREATHE] = {"BREATHE", B_LFO}, [M_FX] = {"FX", B_FX},
    [M_MASTER] = {"MASTER", B_GLO}, [M_GLOBAL] = {"GLOBAL", B_GLO},    [M_TYPE] = {"TYPE", B_REC},
};

/* objects: the fields first, then the sounds */
#define NOBJ (G8_PAGE_FIELDS + G8_PAGE_SOUNDS)
#define IS_SOUND(o) ((o) >= G8_PAGE_FIELDS)
#define SOUND_OF(o) ((o) - G8_PAGE_FIELDS)

/* ------------------------------------------------------------- settings --- */
/* Saved as five store objects: the controls and the canvas (tempo, key, the pages' places), then a page each.
 * Another magic in any of them loads the default canvas. */
#define SET_MAGIC 0x47384D34u            /* "G8M4" */
#define PAGE_MAGIC 0x47385034u           /* "G8P4" */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t mode;                        /* knob page shown */
    uint8_t sel;                         /* selected object */
    uint8_t key_sound;                   /* the sound the keys play */
    uint8_t running;
    uint8_t page;                        /* the page shown */
    uint8_t epage;                       /* EDIT's page of four values */
    uint8_t rsv;
    uint8_t preset[G8_PAGES];            /* the preset each page last loaded, where PRESET turns from */
    uint32_t seed;
    float tempo;
    uint8_t root, scale, rsv2[2];
    g8_slot slot[G8_PAGES];
} settings_t;
typedef struct {
    uint32_t magic;
    g8_patch p;
} page_rec;
typedef char settings_fit[sizeof(settings_t) <= PLAT_STORE_MAX && sizeof(page_rec) <= PLAT_STORE_MAX ? 1 : -1];
static settings_t set;
static page_rec rec;                     /* a page on its way to or from the store */
static uint8_t set_dirty;

/* --------------------------------------------------------------- engine --- */
static g8_master_patch mp;               /* the canvas: what the controls edit and the engine plays */
static g8_master eng;                    /* the audio interrupt's */
static PLAT_POOL g8_work work;           /* the engine's big buffers and the buses' lines */
#define PATCH (mp.page[set.page])        /* the page shown */
#define CUR (eng.page[set.page])         /* and its engine, for the screen */

/* Changes the render makes itself at the start of a block, so it never plays half of one: a whole page replaced
 * (a preset), or an object's type. The controls fill in the request and set req_kind last; the render clears it. */
enum { REQ_NONE, REQ_PAGE, REQ_TYPE };
static volatile uint8_t req_kind, req_page, req_obj;
static volatile int8_t req_type;
static g8_patch req_patch;

/* key notes from the main loop to the render: one writer, one reader */
#define EVQ 32u
static volatile uint32_t evq[EVQ];
static volatile uint32_t evq_head, evq_tail;
static volatile uint8_t keys_to;         /* the sound MIDI in plays */

static volatile uint8_t keys_page;       /* and on which page */

static void ev_push(int32_t note, uint32_t vel, int on, int sound)
{
    uint32_t h = evq_head;
    if (h - evq_tail >= EVQ)
        return;                          /* full: the render is far behind; drop it */
    evq[h % EVQ] = (uint32_t)note | vel << 8 | (uint32_t)(on != 0) << 16 | (uint32_t)sound << 20 |
                   (uint32_t)set.page << 24;
    evq_head = h + 1u;
}

static void play(uint32_t e)
{
    int sound = (int)(e >> 20 & 15u);
    g8_page *pg = &eng.page[(e >> 24) % G8_PAGES];
    float note = (float)(e & 0x7Fu);
    if (e >> 16 & 1u)
        g8_page_key_on(pg, sound, note, (float)((e >> 8) & 0x7Fu) / 127.0f);
    else
        g8_page_key_off(pg, sound, note);
}

static void midi_in(void)                /* audio interrupt: what came in over USB and TRS */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st == 0x90u && d2)
            play(d1 | d2 << 8 | 1u << 16 | (uint32_t)keys_to << 20 | (uint32_t)keys_page << 24);
        else if (st == 0x80u || st == 0x90u)
            play(d1 | (uint32_t)keys_to << 20 | (uint32_t)keys_page << 24);
    }
}

/* the render's own cost, on plat_ticks24's clock: average and peak in tenths of a percent of a block's time */
static volatile uint32_t load_avg_q8;    /* average, x256 */
static volatile uint32_t load_peak;      /* the highest since the screen last took it */
static volatile uint32_t load_peak_all;  /* the highest since boot */
static volatile int32_t voices_now;
static volatile uint32_t notes_total;
static volatile uint32_t out_peak;       /* the output's peak since the last look, x1000 */

/* a type for an object, as REC asks: a field or sound of that type in its slot, where it was, or none */
static void set_type(g8_patch *p, int o, int type)
{
    if (o < G8_PAGE_FIELDS) {
        g8_field *f = &p->field[o];
        float x = f->type >= 0 ? f->x : 0.0f, y = f->type >= 0 ? f->y : 0.0f;
        if (type < 0)
            f->type = -1;
        else
            g8_patch_field(p, o, type, (uint8_t)(1 + o), x, y);
    } else {
        int i = o - G8_PAGE_FIELDS;
        g8_sound *s = &p->sound[i];
        float x = s->type >= 0 ? s->x : 0.0f, y = s->type >= 0 ? s->y : 0.0f, size = s->type >= 0 ? s->size : 40.0f;
        if (type < 0)
            s->type = -1;
        else {
            g8_patch_sound(p, i, type, (uint8_t)(101 + i), x, y, 0);
            s->size = size;
        }
    }
}

static void requests(void)               /* audio interrupt, before the block */
{
    uint8_t k = req_kind;
    if (k == REQ_PAGE) {
        g8_page_stop(&eng.page[req_page]);
        mp.page[req_page] = req_patch;
    } else if (k == REQ_TYPE) {
        if (req_obj >= G8_PAGE_FIELDS)
            g8_page_stop_sound(&eng.page[req_page], req_obj - G8_PAGE_FIELDS);
        else
            g8_page_stop(&eng.page[req_page]);   /* a field's own state belongs to its type */
        set_type(&mp.page[req_page], req_obj, req_type);
    }
    if (k)
        req_kind = REQ_NONE;
}

static float out_l[APP_BLOCK], out_r[APP_BLOCK];
static float gain_now;                   /* glides to MASTER: no step at a block's edge */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), i, cost, budget, total = 0;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    while (evq_tail != evq_head) {
        play(evq[evq_tail % EVQ]);
        evq_tail = evq_tail + 1u;
    }
    midi_in();
    requests();
    eng.running = set.running;
    g8_master_render(&eng, out_l, out_r, n);
    for (i = 0; i < n; i++) {
        float a = out_l[i] < 0.0f ? -out_l[i] : out_l[i], b = out_r[i] < 0.0f ? -out_r[i] : out_r[i];
        uint32_t q = (uint32_t)((a > b ? a : b) * 1000.0f);
        if (q > out_peak)
            out_peak = q;
        gain_now += (gain - gain_now) * 0.004f;
        lr[2 * i] = (int32_t)(out_l[i] * gain_now);
        lr[2 * i + 1] = (int32_t)(out_r[i] * gain_now);
    }
    voices_now = g8_pool_active(&eng.pool);
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        total += CUR.notes[i];
    notes_total = total;
    /* tenths of a percent of the time this block lasts */
    budget = n * (uint32_t)(PLAT_TICKS_PER_US * 1000000u / 44100u);
    cost = (plat_ticks24() - t0) * 1000u / (budget ? budget : 1u);
    load_avg_q8 = load_avg_q8 - (load_avg_q8 >> 6) + (cost << 2);   /* ~64-block average (1/64 of cost x256) */
    if (cost > load_peak)
        load_peak = cost;
    if (cost > load_peak_all)
        load_peak_all = cost;
}

void app_panic(void)
{
    evq_tail = evq_head;
    g8_master_silence(&eng);
}

/* ------------------------------------------------------- the objects --- */
static const g8_field_type *ftype(int o)
{
    const g8_field *f;
    if (IS_SOUND(o))
        return 0;
    f = &PATCH.field[o];
    return f->type < 0 ? 0 : g8_field_types[f->type];
}

static int obj_exists(int o)
{
    return IS_SOUND(o) ? PATCH.sound[SOUND_OF(o)].type >= 0 : PATCH.field[o].type >= 0;
}

static uint16_t obj_colour(int o)
{
    const g8_field_type *t = ftype(o);
    if (!obj_exists(o))
        return C_INK_DIM;
    if (IS_SOUND(o))
        return SOUND_COLOUR[SOUND_OF(o)];
    return t ? ROLE_COLOUR[t->role] : C_INK_DIM;
}

static g8_motion *obj_motion(int o)
{
    return IS_SOUND(o) ? &PATCH.sound[SOUND_OF(o)].mot : &PATCH.field[o].mot;
}

/* which objects a knob page's SELECT steps through */
static int obj_in_mode(int o, int mode)
{
    const g8_field_type *t = ftype(o);
    if (mode == M_TYPE)
        return 1;                        /* every slot, the empty ones too */
    if (!obj_exists(o))
        return 0;
    switch (mode) {
    case M_PLACE:
    case M_EDIT:
        return IS_SOUND(o) || t->role != G8_ROLE_MAP;
    case M_ENV:
        return IS_SOUND(o);
    case M_GEN:
        return t && t->role == G8_ROLE_GENERATOR;
    case M_TRANS:
        return t && t->role == G8_ROLE_TRANSFORMER;
    case M_MAP:
        return t && t->role == G8_ROLE_MAP;
    case M_FX:
        return t && t->role == G8_ROLE_FX;
    case M_LFO:
    case M_BREATHE:
        return IS_SOUND(o) || t->role != G8_ROLE_MAP;
    default:
        return 0;
    }
}

static int obj_next(int from, int dir, int mode)
{
    int i, o = from;
    for (i = 0; i < NOBJ; i++) {
        o = (o + dir + NOBJ) % NOBJ;
        if (obj_in_mode(o, mode))
            return o;
    }
    return -1;
}

/* ------------------------------------------------------------------ text --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void uint_text(uint32_t u, char *b)
{
    char t[12];
    int n = 0;
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void uint_cat(char *b, uint32_t u)
{
    while (*b)
        b++;
    uint_text(u, b);
}

static void int_text(int32_t v, char *b)
{
    if (v < 0) {
        *b++ = '-';
        v = -v;
    }
    uint_text((uint32_t)v, b);
}

/* v with `dec` decimals (0..3), rounded */
static void fixed_text(float v, int dec, char *b)
{
    static const uint32_t SCALE[] = {1u, 10u, 100u, 1000u};
    uint32_t s = SCALE[dec], x;
    char t[12];
    int k;
    if (v < 0.0f) {
        *b++ = '-';
        v = -v;
    }
    x = (uint32_t)(v * (float)s + 0.5f);
    uint_text(x / s, b);
    if (!dec)
        return;
    while (*b)
        b++;
    *b++ = '.';
    for (k = dec - 1; k >= 0; k--) {
        t[k] = (char)('0' + x % 10u);
        x /= 10u;
    }
    for (k = 0; k < dec; k++)
        *b++ = t[k];
    *b = 0;
}

static void param_text(const g8_param_spec *s, float u, char *b)
{
    float v = g8_param_value(s, u);
    b[0] = 0;
    switch (s->unit) {
    case G8_U_TIME:
        if (v < 1.0f) {
            uint_text((uint32_t)(v * 1000.0f + 0.5f), b);
            text_cat(b, "ms");
        } else {
            fixed_text(v, 2, b);
            text_cat(b, "s");
        }
        break;
    case G8_U_PCT:
        uint_text((uint32_t)(v * 100.0f + 0.5f), b);
        text_cat(b, "%");
        break;
    case G8_U_HZ:
        if (v < 1000.0f) {
            uint_text((uint32_t)(v + 0.5f), b);
            text_cat(b, "HZ");
        } else {
            fixed_text(v / 1000.0f, v < 10000.0f ? 2 : 1, b);
            text_cat(b, "K");
        }
        break;
    case G8_U_CENTS:
        fixed_text(v, v < 10.0f ? 1 : 0, b);
        text_cat(b, "CT");
        break;
    case G8_U_INT:
        uint_text((uint32_t)(v + 0.5f), b);
        break;
    default:
        fixed_text(v, 2, b);
    }
}

static void note_text(int32_t m, char *b)
{
    b[0] = 0;
    text_cat(b, g8_note_names[((m % 12) + 12) % 12]);
    while (*b)
        b++;
    int_text(m / 12 - 1, b);
}

static void obj_name(int o, char *b)
{
    const g8_field_type *t = ftype(o);
    b[0] = 0;
    if (!obj_exists(o)) {
        text_cat(b, IS_SOUND(o) ? "SOUND " : "FIELD ");
        uint_cat(b, (uint32_t)(IS_SOUND(o) ? SOUND_OF(o) : o) + 1u);
        text_cat(b, " EMPTY");
    } else if (IS_SOUND(o)) {
        text_cat(b, g8_sound_types[PATCH.sound[SOUND_OF(o)].type]->name);
        text_cat(b, " ");
        uint_cat(b, (uint32_t)SOUND_OF(o) + 1u);
    } else if (t) {
        text_cat(b, t->name);
    }
}

/* tenths of a percent as "12.3" */
static void load_text(uint32_t tenths, char *b)
{
    char t[4] = {'.', (char)('0' + tenths % 10u), 0, 0};
    uint_text(tenths / 10u, b);
    text_cat(b, t);
}

/* ----------------------------------------------------------- the knobs --- */
/* what each of K1..K4 turns on the knob page shown, for the selected object */
enum { K_NONE, K_X, K_Y, K_SIZE, K_REACH, K_HANDLE, K_PARAM, K_ROOT, K_SCALE, K_PLO, K_PHI, K_TEMPO, K_SEED,
       K_PX, K_PY, K_PREACH, K_PMODE, K_MTYPE, K_MBEATS, K_MSIZE, K_MSHAPE, K_BREATHE, K_BBEATS, K_TYPE };

/* cycle lengths in beats that motion steps through */
static const uint8_t BEATS[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128};
#define NBEATS ((int)sizeof BEATS)

/* EDIT's pages of four: a sound's values before its envelope, or a field's handles */
static int edit_pages(int o)
{
    if (IS_SOUND(o) && obj_exists(o)) {
        int n = g8_sound_types[PATCH.sound[SOUND_OF(o)].type]->env;
        return n > 4 ? (n + 3) / 4 : 1;
    }
    return 1;
}

typedef struct {
    uint8_t what;
    uint8_t idx;
} knob;

static knob knob_of(int k)
{
    knob n = {K_NONE, 0};
    int o = set.sel;
    const g8_field_type *t = ftype(o);
    switch (set.mode) {
    case M_PLACE:
        if (!obj_exists(o))
            break;
        n.what = k == 0 ? K_X : k == 1 ? K_Y : k == 2 ? K_SIZE : IS_SOUND(o) ? K_REACH : K_HANDLE;
        if (n.what == K_HANDLE && (!t || !t->nhandles))
            n.what = K_NONE;
        break;
    case M_EDIT:
    case M_GEN:
    case M_TRANS:
    case M_ENV:
    case M_FX:
        if (!obj_exists(o))
            break;
        if (IS_SOUND(o)) {
            const g8_sound_type *st = g8_sound_types[PATCH.sound[SOUND_OF(o)].type];
            int i = set.mode == M_ENV ? st->env + k : (set.epage % edit_pages(o)) * 4 + k;
            if (i < (set.mode == M_ENV ? st->nparams : st->env))
                n.what = K_PARAM, n.idx = (uint8_t)i;
        } else if (t && k < t->nhandles) {
            n.what = K_HANDLE, n.idx = (uint8_t)k;
        }
        break;
    case M_LFO:
        if (obj_in_mode(o, M_LFO))
            n.what = k == 0 ? K_MTYPE : k == 1 ? K_MBEATS : k == 2 ? K_MSIZE : K_MSHAPE;
        if (n.what != K_MTYPE && obj_motion(o)->type == G8_MOT_NONE)
            n.what = K_NONE;
        if (n.what == K_MSHAPE && obj_motion(o)->type == G8_MOT_DRIFT)
            n.what = K_NONE;
        break;
    case M_BREATHE:
        if (obj_in_mode(o, M_BREATHE))
            n.what = k == 0 ? K_BREATHE : k == 1 ? K_BBEATS : K_NONE;
        break;
    case M_TYPE:
        if (k == 0)
            n.what = K_TYPE;
        break;
    case M_MAP:
        n.what = k == 0 ? K_ROOT : k == 1 ? K_SCALE : k == 2 ? K_PLO : K_PHI;
        break;
    case M_MASTER:
        n.what = k == 0 ? K_PX : k == 1 ? K_PY : k == 2 ? K_PREACH : K_PMODE;
        break;
    case M_GLOBAL:
        n.what = k == 0 ? K_TEMPO : k == 1 ? K_SEED : K_NONE;
        break;
    }
    return n;
}

/* the map whose y axis sets pitch: the topmost */
static g8_field *pitch_map(int *axis)
{
    int i, a;
    for (i = G8_PAGE_FIELDS - 1; i >= 0; i--) {
        g8_field *f = &PATCH.field[i];
        if (f->type < 0 || g8_field_types[f->type]->role != G8_ROLE_MAP)
            continue;
        for (a = 0; a < 2; a++)
            if (f->axis_to[a] == G8_TO_PITCH) {
                *axis = a;
                return f;
            }
    }
    return 0;
}

static void knob_label(knob n, char *b)
{
    static const char *const L[] = {"", "X", "Y", "SIZE", "REACH", "", "", "KEY", "SCALE", "LOW", "HIGH", "TEMPO",
                                    "SEED", "X", "Y", "REACH", "MODE", "MOTION", "BEATS", "", "", "BREATHE", "BEATS",
                                    "TYPE"};
    static const char *const SIZE_L[G8_NMOTIONS] = {"", "RADIUS", "AMOUNT", "REACH", "LENGTH", "SIZE"};
    static const char *const SHAPE_L[G8_NMOTIONS] = {"", "PHASE", "", "ANGLE", "SWING", "RATIO"};
    b[0] = 0;
    if (n.what == K_HANDLE)
        text_cat(b, ftype(set.sel)->handle[n.idx].label);
    else if (n.what == K_PARAM)
        text_cat(b, g8_sound_types[PATCH.sound[SOUND_OF(set.sel)].type]->params[n.idx].label);
    else if (n.what == K_MSIZE)
        text_cat(b, SIZE_L[obj_motion(set.sel)->type]);
    else if (n.what == K_MSHAPE)
        text_cat(b, SHAPE_L[obj_motion(set.sel)->type]);
    else
        text_cat(b, L[n.what]);
}

static float *obj_xy(int o, int y)
{
    if (IS_SOUND(o))
        return y ? &PATCH.sound[SOUND_OF(o)].y : &PATCH.sound[SOUND_OF(o)].x;
    return y ? &PATCH.field[o].y : &PATCH.field[o].x;
}

/* the value as text, and where it sits in its range (0..1) for the bar */
static float knob_value(knob n, char *b)
{
    int o = set.sel, ax;
    g8_field *pm;
    b[0] = 0;
    switch (n.what) {
    case K_X:
    case K_Y: {
        float v = *obj_xy(o, n.what == K_Y), half = (n.what == K_Y ? G8_PAGE_H : G8_PAGE_W) * 0.5f;
        int_text((int32_t)(v < 0.0f ? v - 0.5f : v + 0.5f), b);
        return (v + half) / (2.0f * half);
    }
    case K_SIZE:
        if (IS_SOUND(o)) {
            float s = PATCH.sound[SOUND_OF(o)].size;
            uint_text((uint32_t)(s + 0.5f), b);
            return (s - 12.0f) / 84.0f;
        } else {
            float s = PATCH.field[o].w;
            uint_text((uint32_t)(s + 0.5f), b);
            return (s - 40.0f) / 1560.0f;
        }
    case K_REACH: {
        float r = PATCH.sound[SOUND_OF(o)].reach;
        b[0] = 'x';
        fixed_text(r, 1, b + 1);
        return r / 24.0f;
    }
    case K_HANDLE: {
        const g8_field_type *t = ftype(o);
        const float *h = PATCH.field[o].hnd;
        if (t->handle[n.idx].text)
            t->handle[n.idx].text(h, b);
        else {
            uint_text((uint32_t)(h[n.idx] * 100.0f + 0.5f), b);
            text_cat(b, "%");
        }
        return h[n.idx];
    }
    case K_PARAM: {
        const g8_sound *s = &PATCH.sound[SOUND_OF(o)];
        param_text(&g8_sound_types[s->type]->params[n.idx], s->u[n.idx], b);
        return s->u[n.idx];
    }
    case K_ROOT:
        text_cat(b, g8_note_names[mp.root]);
        return (float)mp.root / 11.0f;
    case K_SCALE:
        text_cat(b, g8_scales[mp.scale].name);
        return (float)mp.scale / (float)(g8_nscales - 1);
    case K_PLO:
    case K_PHI:
        if (!(pm = pitch_map(&ax)))
            return 0.0f;
        {
            float v = n.what == K_PLO ? pm->axis_min[ax] : pm->axis_max[ax];
            note_text((int32_t)(v + 0.5f), b);
            return (v - G8_MIDI_MIN) / (G8_MIDI_MAX - G8_MIDI_MIN);
        }
    case K_PX:
    case K_PY: {
        float v = n.what == K_PX ? mp.slot[set.page].x : mp.slot[set.page].y;
        float half = (n.what == K_PY ? G8_PAGE_H : G8_PAGE_W) * 0.5f;
        int_text((int32_t)(v < 0.0f ? v - 0.5f : v + 0.5f), b);
        return (v + half) / (2.0f * half);
    }
    case K_PREACH:
        uint_text((uint32_t)(mp.slot[set.page].reach + 0.5f), b);
        return mp.slot[set.page].reach / 800.0f;
    case K_PMODE: {
        static const char *const M[G8_NSLOT_MODES] = {"OFF", "RUN", "LISTEN"};
        text_cat(b, M[mp.slot[set.page].mode]);
        return (float)mp.slot[set.page].mode / (float)(G8_NSLOT_MODES - 1);
    }
    case K_TEMPO:
        uint_text((uint32_t)(mp.tempo + 0.5f), b);
        return (mp.tempo - 20.0f) / 280.0f;
    case K_MTYPE:
        text_cat(b, g8_motion_names[obj_motion(o)->type]);
        return (float)obj_motion(o)->type / (float)(G8_NMOTIONS - 1);
    case K_MBEATS:
    case K_BBEATS: {
        float v = n.what == K_MBEATS ? obj_motion(o)->beats : obj_motion(o)->breathe_beats;
        uint_text((uint32_t)(v + 0.5f), b);
        text_cat(b, " BT");
        return v / 128.0f;
    }
    case K_MSIZE:
        uint_text((uint32_t)(obj_motion(o)->size + 0.5f), b);
        return obj_motion(o)->size / 400.0f;
    case K_MSHAPE: {
        const g8_motion *m = obj_motion(o);
        static const char *const LISS[6] = {"1:2", "2:3", "3:4", "1:3", "3:5", "4:5"};
        if (m->type == G8_MOT_LISSAJOUS)
            text_cat(b, LISS[(int)(m->shape * 5.0f + 0.5f)]);
        else if (m->type == G8_MOT_ORBIT) {
            uint_text((uint32_t)(m->shape * 100.0f + 0.5f), b);
            text_cat(b, "%");
        } else {
            uint_text((uint32_t)(m->shape * (m->type == G8_MOT_PENDULUM ? 180.0f : 360.0f) + 0.5f), b);
            text_cat(b, " DEG");
        }
        return m->shape;
    }
    case K_BREATHE:
        uint_text((uint32_t)(obj_motion(o)->breathe * 100.0f + 0.5f), b);
        text_cat(b, "%");
        return obj_motion(o)->breathe;
    case K_TYPE:
        if (req_kind == REQ_TYPE && req_obj == o) {   /* asked for, and not made yet */
            int t = req_type;
            text_cat(b, t < 0 ? "NONE" : IS_SOUND(o) ? g8_sound_types[t]->name : g8_field_types[t]->name);
            return (float)(t + 1) / (float)(IS_SOUND(o) ? g8_nsound_types : g8_nfield_types);
        }
        if (!obj_exists(o)) {
            text_cat(b, "NONE");
            return 0.0f;
        }
        if (IS_SOUND(o)) {
            text_cat(b, g8_sound_types[PATCH.sound[SOUND_OF(o)].type]->name);
            return (float)(PATCH.sound[SOUND_OF(o)].type + 1) / (float)g8_nsound_types;
        }
        text_cat(b, ftype(o)->name);
        return (float)(PATCH.field[o].type + 1) / (float)g8_nfield_types;
    case K_SEED:
        uint_text(mp.seed, b);
        return (float)(mp.seed % 100u) / 99.0f;
    }
    return 0.0f;
}

static void knob_turn(knob n, int32_t d)
{
    int o = set.sel, ax;
    float fd = (float)d;
    g8_field *pm;
    switch (n.what) {
    case K_X:
    case K_Y: {
        float *v = obj_xy(o, n.what == K_Y), half = (n.what == K_Y ? G8_PAGE_H : G8_PAGE_W) * 0.5f;
        *v = g8_clampf(*v + 8.0f * fd, -half, half);
        break;
    }
    case K_SIZE:
        if (IS_SOUND(o))
            PATCH.sound[SOUND_OF(o)].size = g8_clampf(PATCH.sound[SOUND_OF(o)].size + 2.0f * fd, 12.0f, 96.0f);
        else {
            g8_field *f = &PATCH.field[o];
            float k = f->w + (f->w >= 800.0f ? 16.0f : 8.0f) * fd;
            k = g8_clampf(k, 40.0f, 1600.0f);
            if (ftype(o)->shape == G8_SHAPE_RECT)
                f->h = g8_clampf(f->h * k / f->w, 24.0f, 1600.0f);
            else
                f->h = k;
            f->w = k;
        }
        break;
    case K_REACH:
        PATCH.sound[SOUND_OF(o)].reach = g8_clampf(PATCH.sound[SOUND_OF(o)].reach + 0.25f * fd, 0.0f, 24.0f);
        break;
    case K_HANDLE:
        PATCH.field[o].hnd[n.idx] = g8_clampf(PATCH.field[o].hnd[n.idx] + 0.02f * fd, 0.0f, 1.0f);
        break;
    case K_PARAM:
        PATCH.sound[SOUND_OF(o)].u[n.idx] = g8_clampf(PATCH.sound[SOUND_OF(o)].u[n.idx] + 0.01f * fd, 0.0f,
                                                          1.0f);
        break;
    case K_ROOT:
        mp.root = (uint8_t)(((int32_t)mp.root + d % 12 + 12) % 12);
        break;
    case K_SCALE: {
        int32_t s = (int32_t)mp.scale + d;
        mp.scale = (uint8_t)(s < 0 ? 0 : s >= g8_nscales ? g8_nscales - 1 : s);
        break;
    }
    case K_PLO:
    case K_PHI:
        if ((pm = pitch_map(&ax))) {
            float *v = n.what == K_PLO ? &pm->axis_min[ax] : &pm->axis_max[ax];
            *v = g8_clampf((float)(int32_t)(*v + 0.5f) + fd, G8_MIDI_MIN, G8_MIDI_MAX);
        }
        break;
    case K_PX:
        mp.slot[set.page].x = g8_clampf(mp.slot[set.page].x + 8.0f * fd, -400.0f, 400.0f);
        break;
    case K_PY:
        mp.slot[set.page].y = g8_clampf(mp.slot[set.page].y + 8.0f * fd, -240.0f, 240.0f);
        break;
    case K_PREACH:
        mp.slot[set.page].reach = g8_clampf(mp.slot[set.page].reach + 10.0f * fd, 0.0f, 800.0f);
        break;
    case K_PMODE: {
        int32_t m = (int32_t)mp.slot[set.page].mode + (d > 0 ? 1 : -1);
        mp.slot[set.page].mode = (uint8_t)(m < 0 ? 0 : m >= G8_NSLOT_MODES ? G8_NSLOT_MODES - 1 : m);
        break;
    }
    case K_TEMPO:
        mp.tempo = g8_clampf((float)(int32_t)(mp.tempo + 0.5f) + fd, 20.0f, 300.0f);
        break;
    case K_MTYPE: {
        g8_motion *m = obj_motion(o);
        int32_t t = (int32_t)m->type + (d > 0 ? 1 : -1);
        t = t < 0 ? 0 : t >= G8_NMOTIONS ? G8_NMOTIONS - 1 : t;
        if (m->size <= 0.0f)
            m->size = 40.0f;             /* a motion you can see */
        m->type = (uint8_t)t;
        break;
    }
    case K_MBEATS:
    case K_BBEATS: {
        g8_motion *m = obj_motion(o);
        float *v = n.what == K_MBEATS ? &m->beats : &m->breathe_beats;
        int i = 0;
        while (i < NBEATS - 1 && (float)BEATS[i] < *v - 0.01f)
            i++;
        i += d > 0 ? 1 : -1;
        *v = (float)BEATS[i < 0 ? 0 : i >= NBEATS ? NBEATS - 1 : i];
        break;
    }
    case K_MSIZE:
        obj_motion(o)->size = g8_clampf(obj_motion(o)->size + 5.0f * fd, 0.0f, 400.0f);
        break;
    case K_MSHAPE: {
        g8_motion *m = obj_motion(o);
        m->shape = g8_clampf(m->shape + (m->type == G8_MOT_LISSAJOUS ? 0.2f : 0.02f) * fd, 0.0f, 1.0f);
        break;
    }
    case K_BREATHE:
        obj_motion(o)->breathe = g8_clampf(obj_motion(o)->breathe + 0.02f * fd, 0.0f, 1.0f);
        break;
    case K_TYPE: {
        int cur = IS_SOUND(o) ? PATCH.sound[SOUND_OF(o)].type : PATCH.field[o].type;
        int nt = IS_SOUND(o) ? g8_nsound_types : g8_nfield_types;
        int t = (cur < 0 ? -1 : cur) + (d > 0 ? 1 : -1);
        t = t < -1 ? -1 : t >= nt ? nt - 1 : t;
        if (t != cur && req_kind == REQ_NONE) {   /* the render makes the change, between blocks */
            req_page = set.page;
            req_obj = (uint8_t)o;
            req_type = (int8_t)t;
            req_kind = REQ_TYPE;
        }
        break;
    }
    case K_SEED:
        mp.seed = (uint32_t)((int32_t)mp.seed + d);
        break;
    }
}

/* ------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    int i;
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.mode = M_PLACE;
    set.sel = G8_PAGE_FIELDS;            /* the first sound */
    set.key_sound = 0;
    set.running = 1;
    set.page = 0;
    set.epage = 0;
    g8_master_patch_default(&mp);
    for (i = 0; i < G8_PAGES; i++)
        set.preset[i] = (uint8_t)(i % G8_NPRESETS);
}

static int motion_ok(const g8_motion *m)
{
    return m->type < G8_NMOTIONS && m->beats >= 0.25f && m->beats <= 256.0f && m->size >= 0.0f && m->size <= 400.0f &&
           m->shape >= 0.0f && m->shape <= 1.0f && m->breathe >= 0.0f && m->breathe <= 1.0f &&
           m->breathe_beats >= 0.25f && m->breathe_beats <= 256.0f;
}

static int page_ok(const g8_patch *p)
{
    int i, j;
    for (i = 0; i < G8_PAGE_FIELDS; i++) {
        const g8_field *f = &p->field[i];
        if (f->type < 0)
            continue;
        if (f->type >= g8_nfield_types || !(f->w > 0.0f && f->w <= 1600.0f && f->h > 0.0f && f->h <= 1600.0f) ||
            !(f->x >= -400.0f && f->x <= 400.0f && f->y >= -240.0f && f->y <= 240.0f) || !motion_ok(&f->mot))
            return 0;
        for (j = 0; j < G8_MAX_HANDLES; j++)
            if (!(f->hnd[j] >= 0.0f && f->hnd[j] <= 1.0f))
                return 0;
    }
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        const g8_sound *s = &p->sound[i];
        if (s->type < 0)
            continue;
        if (s->type >= g8_nsound_types || !(s->size >= 12.0f && s->size <= 96.0f) ||
            !(s->reach >= 0.0f && s->reach <= 24.0f) || !(s->x >= -400.0f && s->x <= 400.0f && s->y >= -240.0f &&
                                                         s->y <= 240.0f) || !motion_ok(&s->mot))
            return 0;
        for (j = 0; j < G8_MAX_PARAMS; j++)
            if (!(s->u[j] >= 0.0f && s->u[j] <= 1.0f))
                return 0;
    }
    return 1;
}

static int settings_ok(void)
{
    int p;
    if (set.magic != SET_MAGIC || set.octave < -2 || set.octave > 2 || set.mode >= NMODES || set.sel >= NOBJ ||
        set.key_sound >= G8_PAGE_SOUNDS || set.page >= G8_PAGES || set.epage > 2 || set.root > 11 ||
        set.scale >= (uint8_t)g8_nscales || !(set.tempo >= 20.0f && set.tempo <= 300.0f))
        return 0;
    for (p = 0; p < G8_PAGES; p++) {
        const g8_slot *sl = &set.slot[p];
        if (set.preset[p] >= G8_NPRESETS || sl->mode >= G8_NSLOT_MODES ||
            !(sl->x >= -400.0f && sl->x <= 400.0f && sl->y >= -240.0f && sl->y <= 240.0f && sl->reach >= 0.0f &&
              sl->reach <= 800.0f))
            return 0;
    }
    return 1;
}

static void settings_load(void)
{
    int p;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok()) {
        settings_defaults();
        return;
    }
    for (p = 0; p < G8_PAGES; p++) {
        if (plat_store_load(OBJ_PAGE1 + (uint32_t)p, &rec, sizeof rec) != (int)sizeof rec || rec.magic != PAGE_MAGIC ||
            !page_ok(&rec.p)) {
            settings_defaults();
            return;
        }
        mp.page[p] = rec.p;
    }
    mp.seed = set.seed;
    mp.tempo = set.tempo;
    mp.root = set.root;
    mp.scale = set.scale;
    for (p = 0; p < G8_PAGES; p++)
        mp.slot[p] = set.slot[p];
}

static int settings_save(void)
{
    int p;
    set.seed = mp.seed;
    set.tempo = mp.tempo;
    set.root = mp.root;
    set.scale = mp.scale;
    for (p = 0; p < G8_PAGES; p++)
        set.slot[p] = mp.slot[p];
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set))
        return -1;
    for (p = 0; p < G8_PAGES; p++) {
        rec.magic = PAGE_MAGIC;
        rec.p = mp.page[p];
        if (plat_store_save(OBJ_PAGE1 + (uint32_t)p, &rec, sizeof rec))
            return -1;
    }
    return 0;
}

void app_init(void)
{
    g8_math_init();
    settings_load();
    g8_master_init(&eng, &mp, APP_SR, &work);
    eng.running = set.running;
    keys_to = set.key_sound;
    keys_page = set.page;
}

/* -------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint16_t msg_colour;
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t seen[G8_PAGE_SOUNDS];
    float swell[G8_PAGE_SOUNDS];         /* each sound's swell after a note, 1 falling to 0 */
    uint32_t peak_shown, peak_until;     /* the peak, held a second on the screen */
    uint32_t pseen[G8_PAGES];
    float pswell[G8_PAGES];              /* each page's swell on the master after its notes */
    uint8_t redraw_head, redraw_page, redraw_cards;
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw_head = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void say_obj(void)
{
    char t[16];
    obj_name(set.sel, t);
    ui.msg_colour = obj_colour(set.sel);
    app_say(t, MODE[set.mode].name);
}

static void select_obj(int o)
{
    if (o < 0 || o == set.sel)
        return;
    set.sel = (uint8_t)o;
    if (IS_SOUND(o)) {
        set.key_sound = (uint8_t)SOUND_OF(o);
        keys_to = set.key_sound;
    }
    ui.redraw_cards = ui.redraw_page = 1;
}

static void page_select(int p)
{
    char t[8] = "PAGE ";
    int i;
    p = (p % G8_PAGES + G8_PAGES) % G8_PAGES;
    set.page = (uint8_t)p;
    keys_page = (uint8_t)p;
    if (PATCH.sound[set.key_sound].type < 0)   /* the keys play a sound this page has */
        for (i = 0; i < G8_PAGE_SOUNDS; i++)
            if (PATCH.sound[i].type >= 0) {
                set.key_sound = (uint8_t)i;
                break;
            }
    keys_to = set.key_sound;
    if (!MASTER_VIEW && !obj_in_mode(set.sel, set.mode)) {
        int o = obj_next(set.sel, 1, set.mode);
        if (o >= 0)
            set.sel = (uint8_t)o;
    }
    t[5] = (char)('1' + p);
    t[6] = 0;
    ui.msg_colour = C_INK;
    {
        static const char *const M[G8_NSLOT_MODES] = {"OFF", "RUN", "LISTEN"};
        app_say(t, M[mp.slot[p].mode]);
    }
    ui.redraw_cards = ui.redraw_page = 1;
}

static void mode_select(int m)
{
    char t[16];
    if (m == M_MASTER && set.mode == M_MASTER)
        m = M_GLOBAL;                    /* GLO again: the global values */
    if (m == M_LFO && set.mode == M_LFO)
        m = M_BREATHE;                   /* LFO again: breathing */
    if (m == M_EDIT && set.mode == M_EDIT)
        set.epage = (uint8_t)((set.epage + 1u) % (uint32_t)edit_pages(set.sel));   /* EDIT again: its next four */
    else if (m == M_EDIT)
        set.epage = 0;
    set.mode = (uint8_t)m;
    if (MASTER_VIEW) {
        ui.redraw_cards = ui.redraw_page = ui.redraw_head = 1;
        ui.msg_colour = C_INK;
        app_say(MODE[m].name, "");
        return;
    }
    if (!obj_in_mode(set.sel, m)) {      /* a layer's button picks one of that layer's objects */
        int o = obj_next(set.sel, 1, m);
        if (o >= 0)
            select_obj(o);
    }
    ui.redraw_cards = ui.redraw_page = 1;
    if (m == M_FX && !obj_in_mode(set.sel, m)) {
        ui.msg_colour = C_FX;
        app_say("FX", "NONE ON PAGE");
    } else if (m == M_MAP) {
        ui.msg_colour = C_MAP;
        app_say(MODE[m].name, "");
    } else if (m == M_EDIT && edit_pages(set.sel) > 1) {
        obj_name(set.sel, t);
        ui.msg_colour = obj_colour(set.sel);
        {
            char u[12] = "EDIT ";
            uint_cat(u, set.epage + 1u);
            text_cat(u, "/");
            uint_cat(u, (uint32_t)edit_pages(set.sel));
            app_say(t, u);
        }
    } else {
        say_obj();
    }
}

/* PRESET: the next or previous preset into the page shown, with its tempo and key for the whole canvas */
static void preset_step(int32_t d)
{
    int p = set.page, i = ((int)set.preset[p] + (int)d % G8_NPRESETS + G8_NPRESETS) % G8_NPRESETS;
    if (req_kind != REQ_NONE)
        return;                          /* the last change is still on its way */
    g8_preset_load(&req_patch, i);
    mp.tempo = req_patch.tempo;
    mp.root = req_patch.root;
    mp.scale = req_patch.scale;
    req_page = (uint8_t)p;
    req_kind = REQ_PAGE;
    set.preset[p] = (uint8_t)i;
    set_dirty = 1;
    if (!obj_in_mode(set.sel, set.mode) && !MASTER_VIEW) {
        int o;
        set.sel = G8_PAGE_FIELDS;        /* it may not have the object selected: start from its first sound */
        if (!obj_in_mode(set.sel, set.mode) && (o = obj_next(set.sel, 1, set.mode)) >= 0)
            set.sel = (uint8_t)o;
    }
    ui.msg_colour = C_INK;
    app_say("PRESET", g8_preset_names[i]);
    ui.redraw_cards = ui.redraw_page = 1;
}

static void octave_step(int32_t d)
{
    int32_t o = set.octave + d;
    char t[4];
    if (o < -2 || o > 2)
        return;
    set.octave = (int8_t)o;
    t[0] = o < 0 ? '-' : '+';
    t[1] = (char)('0' + (o < 0 ? -o : o));
    t[2] = 0;
    ui.msg_colour = C_INK;
    app_say("OCTAVE", t);
}

static const char *const BTN_NAME[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, m;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            ev_push(note, v ? v : 1u, 1, set.key_sound);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ev_push(note, 0, 0, set.key_sound);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        for (m = 0; m < NMODES; m++)
            if (MODE[m].button == k)
                break;
        if (m < NMODES)
            mode_select((int)m);
        else if (k == B_OCTDN)
            octave_step(-1);
        else if (k == B_OCTUP)
            octave_step(1);
        else if (k == B_PLAY) {
            set.running = !set.running;
            ui.msg_colour = C_INK;
            app_say(set.running ? "PLAY" : "STOP", "");
        } else if (k == B_SAVE) {
            ui.msg_colour = C_INK;
            if (settings_save() == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
        } else {
            ui.msg_colour = C_INK_DIM;
            app_say(BTN_NAME[k], "EMPTY");
        }
    }
    e = plat_enc(EN_SELECT);
    if (e && MASTER_VIEW)                    /* on the master, SELECT picks the page */
        page_select((int)set.page + e);
    else if (e) {                            /* SELECT: the next object in this layer */
        int o = set.sel;
        int32_t i, steps = e < 0 ? -e : e;
        for (i = 0; i < steps; i++) {
            int nx = obj_next(o, e < 0 ? -1 : 1, MASTER_VIEW ? M_PLACE : set.mode);
            if (nx >= 0)
                o = nx;
        }
        select_obj(o);
        say_obj();
    }
    if ((e = plat_enc(EN_ALGO)) != 0)        /* ALGORITHM: the page */
        page_select((int)set.page + e);
    if ((e = plat_enc(EN_PRESET)) != 0)      /* PRESET: a preset page */
        preset_step(e);
    for (k = 0; k < 4u; k++) {               /* K1..K4: the four values of the knob page shown */
        knob n;
        char l[16], v[16];
        if (!(e = plat_enc((int)(EN_K1 + k))))
            continue;
        n = knob_of((int)k);
        if (n.what == K_NONE)
            continue;
        knob_turn(n, e);
        set_dirty = 1;
        ui.redraw_cards = ui.redraw_page = 1;
        knob_label(n, l);
        knob_value(n, v);
        ui.msg_colour = set.mode == M_MAP ? C_MAP : MASTER_VIEW ? C_INK : obj_colour(set.sel);
        app_say(l, v);
    }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | 1u << MODE[set.mode].button | (set_dirty ? 1u << B_SAVE : 0u) |
                  (set.running ? 1u << B_PLAY : 0u),
              keys);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------- drawing --- */
#define HEAD_H 24
#define PAGE_Y 26
#define PAGE_H 144
#define CARDS_Y 172
#define CARDS_H 68
#define SCALE 0.3f                       /* screen pixels a world unit: 800 x 480 fills 240 x 144 */

static int32_t sx(float x) { return 120 + (int32_t)(x * SCALE + (x < 0.0f ? -0.5f : 0.5f)); }
static int32_t sy(float y) { return PAGE_H / 2 - (int32_t)(y * SCALE + (y < 0.0f ? -0.5f : 0.5f)); }

/* a filled disc, only the rows on the canvas: a field may be far bigger than the screen */
static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy, y0 = -r, y1 = r;
    if (cy + y0 < 0)
        y0 = -cy;
    if (cy + y1 >= PAGE_H)
        y1 = PAGE_H - 1 - cy;
    for (dy = y0; dy <= y1; dy++) {
        int32_t w = (int32_t)g8_sqrt((float)(r * r - dy * dy));
        int32_t x0 = cx - w, x1 = cx + w;
        if (x0 < 0)
            x0 = 0;
        if (x1 > 239)
            x1 = 239;
        if (x1 >= x0)
            cv_rect(x0, cy + dy, x1 - x0 + 1, 1, c);
    }
}

/* a filled regular polygon of n sides, a corner straight up: Gener8's glyphs for the sound types */
static void poly(int32_t cx, int32_t cy, int32_t r, int n, uint16_t c)
{
    float px[8], py[8];
    int32_t y, i;
    for (i = 0; i < n; i++) {
        px[i] = (float)cx + (float)r * g8_sin_turns((float)i / (float)n);
        py[i] = (float)cy - (float)r * g8_cos_turns((float)i / (float)n);
    }
    for (y = cy - r; y <= cy + r; y++) {
        float lo = 1e9f, hi = -1e9f, fy = (float)y + 0.5f;
        for (i = 0; i < n; i++) {
            float ax = px[i], ay = py[i], bx = px[(i + 1) % n], by = py[(i + 1) % n];
            if ((fy >= ay && fy < by) || (fy >= by && fy < ay)) {
                float x = ax + (fy - ay) * (bx - ax) / (by - ay);
                lo = x < lo ? x : lo;
                hi = x > hi ? x : hi;
            }
        }
        if (hi >= lo)
            cv_rect((int32_t)(lo + 0.5f), y, (int32_t)(hi + 0.5f) - (int32_t)(lo + 0.5f) + 1, 1, c);
    }
}

static void ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x = r, y = 0, err = 1 - r;
    if (r <= 0) {
        cv_pset(cx, cy, c);
        return;
    }
    while (x >= y) {
        cv_pset(cx + x, cy + y, c);
        cv_pset(cx + y, cy + x, c);
        cv_pset(cx - y, cy + x, c);
        cv_pset(cx - x, cy + y, c);
        cv_pset(cx - x, cy - y, c);
        cv_pset(cx - y, cy - x, c);
        cv_pset(cx + y, cy - x, c);
        cv_pset(cx + x, cy - y, c);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y + h - 1, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, c);
}

static uint16_t mix(uint16_t a, uint16_t b, uint32_t t256)   /* a to b, t in 0..256 */
{
    int32_t ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31, rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
    int32_t t = (int32_t)(t256 > 256u ? 256u : t256);
    return (uint16_t)(((ra + ((rb - ra) * t >> 8)) & 31) << 11 | ((ga + ((gb - ga) * t >> 8)) & 63) << 5 |
                      ((ba + ((bb - ba) * t >> 8)) & 31));
}

static void draw_head(void)
{
    char t[24], u[16];
    uint32_t now = plat_ms();
    int32_t x;
    cv_begin(240, HEAD_H, C_BG);
    if (now < ui.msg_until) {
        x = cv_text(6, 4, &FONT_B, ui.msg[0], ui.msg_colour);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_INK);
    } else {
        if (MASTER_VIEW)
            x = cv_text(6, 4, &FONT_B, APP_NAME, C_INK);
        else {
            t[0] = 'P';
            t[1] = (char)('1' + set.page);
            t[2] = 0;
            x = cv_text(6, 7, &FONT_XS, t, C_INK_DIM);
            obj_name(set.sel, t);
            x = cv_text(x + 6, 4, &FONT_B, t, obj_colour(set.sel));
        }
        cv_text(x + 8, 7, &FONT_XS, MODE[set.mode].name, C_INK_DIM);
        load_text(load_avg_q8 >> 8, t);
        load_text(ui.peak_shown, u);
        text_cat(t, " / ");
        text_cat(t, u);
        text_cat(t, "%");
        cv_text(234 - text_w(&FONT_XS, t), 7, &FONT_XS, t, ui.peak_shown > 900u ? C_WARN : C_INK_DIM);
    }
    cv_rect(0, HEAD_H - 2, 240, 2, set.mode == M_MAP ? C_MAP : MASTER_VIEW ? C_FAINT : obj_colour(set.sel));
    cv_blit(0, 0);
}

/* the pulse as Gener8 draws it: its steps round the rim, the hits lit, turning a step each sixteenth */
static void draw_pulse(const g8_field *f, int32_t cx, int32_t cy, int32_t r, uint16_t c, uint32_t step)
{
    int n = g8_pulse_length(f->hnd), k = g8_pulse_hits(f->hnd), j;
    for (j = 0; j < n; j++) {
        float a = (float)j / (float)n;
        int32_t px = cx + (int32_t)(g8_sin_turns(a) * (float)(r - 4));
        int32_t py = cy - (int32_t)(g8_sin_turns(a + 0.25f) * (float)(r - 4));
        int idx = ((j - (int)(step % (uint32_t)n)) % n + n) % n;
        if (g8_pulse_is_hit(idx, k, n))
            disc(px, py, idx == 0 ? 2 : 1, c);
        else
            cv_pset(px, py, mix(C_BG, c, 90u));
    }
}

/* where an object is now, its motion applied, as the engine places it */
static void obj_pose(int o, float *x, float *y, float *w, float *h)
{
    float dx, dy, sc;
    if (IS_SOUND(o)) {
        const g8_sound *s = &PATCH.sound[SOUND_OF(o)];
        g8_motion_at(&s->mot, PATCH.seed, s->id, CUR.tick, CUR.tfrac, &dx, &dy, &sc);
        *x = s->x + dx;
        *y = s->y + dy;
        *w = *h = s->size * sc;
    } else {
        const g8_field *f = &PATCH.field[o];
        g8_motion_at(&f->mot, PATCH.seed, f->id, CUR.tick, CUR.tfrac, &dx, &dy, &sc);
        *x = f->x + dx;
        *y = f->y + dy;
        *w = f->w * sc;
        *h = f->h * sc;
    }
}

/* the selected object's path over one cycle of its motion, faint dots */
static void draw_path(int o)
{
    const g8_motion *m = obj_motion(o);
    float hx = IS_SOUND(o) ? PATCH.sound[SOUND_OF(o)].x : PATCH.field[o].x;
    float hy = IS_SOUND(o) ? PATCH.sound[SOUND_OF(o)].y : PATCH.field[o].y;
    uint32_t period = (uint32_t)(m->beats * (float)G8_PPQ), i;
    if (m->type == G8_MOT_NONE)
        return;
    if (m->type == G8_MOT_DRIFT)
        period = (uint32_t)(m->beats * (float)G8_PPQ * 4.0f);   /* a while of its wandering */
    for (i = 0; i < 48u; i++) {
        float dx, dy, sc;
        g8_motion_at(m, PATCH.seed, IS_SOUND(o) ? PATCH.sound[SOUND_OF(o)].id : PATCH.field[o].id,
                     CUR.tick + period / 48u * i, CUR.tfrac, &dx, &dy, &sc);
        cv_pset(sx(hx + dx), sy(hy + dy), mix(C_BG, obj_colour(o), 120u));
    }
    disc(sx(hx), sy(hy), 1, mix(C_BG, obj_colour(o), 160u));   /* its home */
}

/* a short name in the middle of a field that has no picture of its own */
static const char *field_tag(const g8_field_type *t)
{
    static char b[4];
    if (t->role == G8_ROLE_TRANSFORMER)
        return "%";
    b[0] = t->name[0];
    b[1] = t->name[1];
    b[2] = t->name[2];
    b[3] = 0;
    return b;
}

static void draw_page(void)
{
    uint32_t sample = CUR.sample, step = CUR.tick / (G8_PPQ / 4u);
    int32_t i, gx, gy;
    char t[16];
    int ax, editing = !MASTER_VIEW && set.mode != M_MAP;
    g8_field *pm = pitch_map(&ax);
    cv_begin(240, PAGE_H, C_BG);
    for (gy = 12; gy < PAGE_H; gy += 24)     /* the page's grid, faint */
        for (gx = 12; gx < 240; gx += 24)
            cv_pset(gx, gy, C_FAINT);
    if (pm && ax == 1) {                     /* every C along the map's pitch axis */
        float lo = pm->axis_min[1], hi = pm->axis_max[1];
        int32_t m;
        for (m = 24; m <= 96 && hi != lo; m += 12) {
            float y = pm->y + ((float)m - (lo + hi) * 0.5f) * pm->h / (hi - lo);
            if (y < pm->y - pm->h * 0.5f || y > pm->y + pm->h * 0.5f)
                continue;
            cv_rect(sx(pm->x - pm->w * 0.5f) + 1, sy(y), (int32_t)(pm->w * SCALE) - 2, 1, mix(C_BG, C_MAP, 40u));
            if (sy(y) < 14 || sy(y) > PAGE_H - 18)
                continue;   /* no room for the name by the edge */
            note_text(m, t);
            cv_text(sx(pm->x - pm->w * 0.5f) + 3, sy(y) - 13, &FONT_XS, t, mix(C_BG, C_MAP, 110u));
        }
    }
    for (i = 0; i < G8_PAGE_FIELDS; i++) {   /* fields, lowest layer first */
        const g8_field *f = &PATCH.field[i];
        const g8_field_type *ft;
        uint16_t c;
        float x, y, w, h;
        int sel = set.sel == i && editing;
        if (f->type < 0)
            continue;
        ft = g8_field_types[f->type];
        c = ROLE_COLOUR[ft->role];
        obj_pose(i, &x, &y, &w, &h);
        if (ft->shape == G8_SHAPE_RECT) {
            int32_t pw = (int32_t)(w * SCALE), ph = (int32_t)(h * SCALE);
            frame(sx(x) - pw / 2, sy(y) - ph / 2, pw, ph, sel || set.mode == M_MAP ? c : mix(C_BG, c, 70u));
        } else {
            int32_t r = (int32_t)(w * 0.5f * SCALE);
            /* a bus's field is often bigger than the page: fainter, so it tints without hiding */
            disc(sx(x), sy(y), r, mix(C_BG, c, sel ? 40u : ft->bus ? 12u : 22u));
            ring(sx(x), sy(y), r, sel ? c : mix(C_BG, c, 140u));
            if (sel)
                ring(sx(x), sy(y), r - 1, c);
            if (ft->schedule == g8_field_pulse.schedule)
                draw_pulse(f, sx(x), sy(y), r, c, step);
            else if (r < 120)
                cv_text(sx(x) - text_w(&FONT_XS, field_tag(ft)) / 2, sy(y) - 5, &FONT_XS, field_tag(ft),
                        mix(C_BG, c, 200u));
        }
    }
    for (i = 0; i < G8_RIPPLES; i++) {       /* ripples, fading as they spread */
        const g8_ripple *r = &CUR.rip[i];
        float rad;
        if (!r->live || r->emitter < 0)
            continue;
        rad = g8_page_ripple_radius(&CUR, sample - r->born);
        if (rad > r->max_r || rad < 0.0f)
            continue;
        ring(sx(r->x), sy(r->y), (int32_t)(rad * SCALE),
             mix(C_BG, SOUND_COLOUR[r->emitter], (uint32_t)((1.0f - rad / r->max_r) * (0.35f + 0.65f * r->vel) * 230.0f)));
    }
    if ((set.mode == M_LFO || set.mode == M_BREATHE) && obj_exists(set.sel))
        draw_path(set.sel);
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {   /* sounds, each type its own shape, swelling as they play */
        const g8_sound *s = &PATCH.sound[i];
        const g8_sound_type *st;
        float x, y, w, h, glow;
        int32_t r, cx, cy;
        uint16_t c = SOUND_COLOUR[i], fill;
        if (s->type < 0)
            continue;
        st = g8_sound_types[s->type];
        obj_pose(G8_PAGE_FIELDS + i, &x, &y, &w, &h);
        cx = sx(x);
        cy = sy(y);
        r = (int32_t)(w * 0.5f * SCALE + 0.5f) + (int32_t)(ui.swell[i] * 4.0f);
        /* a sustained sound glows as it fades in; any sound brightens with a note */
        glow = (st->flags & G8_SOUND_SUSTAINED) ? CUR.srt[i].sus_level : 1.0f;
        fill = mix(C_BG, c, (uint32_t)((90.0f + 60.0f * glow) + ui.swell[i] * 106.0f));
        switch (st->name[0]) {
        case 'S':   /* subtractive: a triangle */
            poly(cx, cy, r + 2, 3, fill);
            break;
        case 'P':   /* pad: a hexagon */
            poly(cx, cy, r + 1, 6, fill);
            break;
        case 'A':   /* additive: a pentagon */
            poly(cx, cy, r + 1, 5, fill);
            break;
        case 'D':   /* drone: a ring */
            disc(cx, cy, r, fill);
            disc(cx, cy, r / 2, C_BG);
            break;
        default:    /* fm: a disc */
            disc(cx, cy, r, fill);
            break;
        }
        if (set.sel == G8_PAGE_FIELDS + i && editing)
            ring(cx, cy, r + 3, C_INK);
        else if (set.key_sound == i)
            ring(cx, cy, r + 2, mix(C_BG, c, 90u));
    }
    if (set.mode == M_TYPE && !obj_exists(set.sel))   /* an empty slot: where a new object will appear */
        ring(sx(0.0f), sy(0.0f), 6, C_INK_DIM);
    uint_text((uint32_t)voices_now, t);
    text_cat(t, "/");
    uint_cat(t, G8_MASTER_VOICES);
    cv_text(8, PAGE_H - 13, &FONT_XS, t, C_INK_DIM);
    t[0] = 0;
    text_cat(t, set.running ? "" : "STOP ");
    uint_cat(t, (uint32_t)(mp.tempo + 0.5f));
    text_cat(t, " ");
    text_cat(t, g8_note_names[mp.root]);
    text_cat(t, " ");
    text_cat(t, g8_scales[mp.scale].name);
    cv_text(232 - text_w(&FONT_XS, t), PAGE_H - 13, &FONT_XS, t, set.running ? C_INK_DIM : C_WARN);
    cv_blit(0, PAGE_Y);
}

static uint16_t slot_colour(int p)
{
    uint8_t m = mp.slot[p].mode;
    return m == G8_SLOT_RUN ? C_GEN : m == G8_SLOT_LISTEN ? C_TRANS : C_INK_DIM;
}

/* the master canvas: each page a disc with its sounds in miniature, its ripples spreading to the others */
static void draw_master(void)
{
    static const char *const M[G8_NSLOT_MODES] = {"OFF", "RUN", "LISTEN"};
    uint32_t sample = eng.sample;
    int32_t i, j, gx, gy;
    char t[16];
    cv_begin(240, PAGE_H, C_BG);
    for (gy = 12; gy < PAGE_H; gy += 24)
        for (gx = 12; gx < 240; gx += 24)
            cv_pset(gx, gy, C_FAINT);
    frame(0, 0, 240, PAGE_H, C_FAINT);
    {   /* the selected page's reach */
        const g8_slot *sl = &mp.slot[set.page];
        if (sl->mode != G8_SLOT_OFF)
            ring(sx(sl->x), sy(sl->y), (int32_t)(sl->reach * SCALE), mix(C_BG, slot_colour(set.page), 60u));
    }
    for (i = 0; i < G8_MASTER_RIPPLES; i++) {
        const g8_ripple *r = &eng.rip[i];
        float rad;
        if (!r->live)
            continue;
        rad = (float)(sample - r->born) * G8_RIPPLE_SPEED * mp.tempo / (60.0f * APP_SR);
        if (rad > r->max_r)
            continue;
        ring(sx(r->x), sy(r->y), (int32_t)(rad * SCALE),
             mix(C_BG, slot_colour(r->emitter), (uint32_t)((1.0f - rad / r->max_r) * (0.35f + 0.65f * r->vel) * 200.0f)));
    }
    for (i = 0; i < G8_PAGES; i++) {
        const g8_slot *sl = &mp.slot[i];
        const g8_patch *pp = &mp.page[i];
        int32_t cx = sx(sl->x), cy = sy(sl->y), r = 24 + (int32_t)(ui.pswell[i] * 4.0f);
        uint16_t c = slot_colour(i);
        disc(cx, cy, r, mix(C_BG, c, sl->mode == G8_SLOT_OFF ? 12u : 30u + (uint32_t)(ui.pswell[i] * 60.0f)));
        ring(cx, cy, r, sl->mode == G8_SLOT_OFF ? C_FAINT : mix(C_BG, c, 170u));
        for (j = 0; j < G8_PAGE_SOUNDS; j++) {   /* its sounds, where they sit on the page */
            const g8_sound *so = &pp->sound[j];
            if (so->type < 0)
                continue;
            disc(cx + (int32_t)(so->x * (19.0f / 400.0f)), cy - (int32_t)(so->y * (12.0f / 240.0f)), 1,
                 sl->mode == G8_SLOT_OFF ? C_INK_DIM : SOUND_COLOUR[j]);
        }
        if (i == set.page)
            ring(cx, cy, r + 3, C_INK);
        t[0] = (char)('1' + i);
        t[1] = 0;
        cv_text(cx - 3, cy - r - 15, &FONT_XS, t, i == set.page ? C_INK : C_INK_DIM);
        cv_text(cx - text_w(&FONT_XS, M[sl->mode]) / 2, cy + r + 2, &FONT_XS, M[sl->mode],
                sl->mode == G8_SLOT_OFF ? C_INK_DIM : c);
    }
    uint_text((uint32_t)voices_now, t);
    text_cat(t, "/");
    uint_cat(t, G8_MASTER_VOICES);
    cv_text(8, PAGE_H - 13, &FONT_XS, t, C_INK_DIM);
    t[0] = 0;
    text_cat(t, set.running ? "" : "STOP ");
    uint_cat(t, (uint32_t)(mp.tempo + 0.5f));
    cv_text(232 - text_w(&FONT_XS, t), PAGE_H - 13, &FONT_XS, t, set.running ? C_INK_DIM : C_WARN);
    cv_blit(0, PAGE_Y);
}

static void draw_cards(void)
{
    int32_t k;
    char l[16], v[16];
    uint16_t c = set.mode == M_MAP ? C_MAP : set.mode == M_MASTER ? slot_colour(set.page)
                                                : MASTER_VIEW ? C_INK : obj_colour(set.sel);
    cv_begin(240, CARDS_H, C_BG);
    for (k = 0; k < 4; k++) {
        knob n = knob_of(k);
        int32_t x = 4 + k * 59, w = 55;
        float u;
        cv_rect(x, 0, w, 1, n.what == K_NONE ? C_FAINT : mix(C_BG, c, 120u));
        v[0] = 'K';
        v[1] = (char)('1' + k);
        v[2] = 0;
        cv_text(x + 2, 52, &FONT_XS, v, C_INK_DIM);
        if (n.what == K_NONE)
            continue;
        knob_label(n, l);
        u = g8_clampf(knob_value(n, v), 0.0f, 1.0f);
        cv_text(x + 2, 6, &FONT_XS, l, C_INK_DIM);
        cv_text(x + 2, 24, text_w(&FONT_S, v) > w - 4 ? &FONT_XS : &FONT_S, v, c);
        cv_rect(x + 2, 46, w - 4, 3, C_FAINT);
        cv_rect(x + 2, 46, (int32_t)(u * (float)(w - 4) + 0.5f), 3, c);
    }
    cv_blit(0, CARDS_Y);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BG);
    ui.msg_colour = C_INK;
    ui.redraw_head = ui.redraw_page = ui.redraw_cards = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms(), pk = load_peak, i;
    int animating = set.running;
    input();
    ann_tick(now);
    load_peak = 0;
    if (pk >= ui.peak_shown || now >= ui.peak_until) {   /* the peak, held a second */
        ui.peak_shown = pk;
        ui.peak_until = now + 1000u;
    }
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        uint32_t n = CUR.notes[i];
        if (n != ui.seen[i]) {               /* a note: its sound swells */
            ui.seen[i] = n;
            ui.swell[i] = 0.4f + 0.6f * CUR.last_vel[i];
        }
        if (ui.swell[i] > 0.0f) {
            ui.swell[i] = ui.swell[i] > 0.05f ? ui.swell[i] * 0.85f : 0.0f;
            animating = 1;
        }
    }
    for (i = 0; i < G8_PAGES; i++) {
        uint32_t n = 0, j;
        for (j = 0; j < G8_PAGE_SOUNDS; j++)
            n += eng.page[i].notes[j];
        if (n != ui.pseen[i]) {
            ui.pseen[i] = n;
            ui.pswell[i] = 1.0f;
        }
        if (ui.pswell[i] > 0.0f) {
            ui.pswell[i] = ui.pswell[i] > 0.05f ? ui.pswell[i] * 0.85f : 0.0f;
            animating = 1;
        }
    }
    for (i = 0; i < G8_RIPPLES && !animating; i++)
        animating = CUR.rip[i].live;
    for (i = 0; i < G8_MASTER_RIPPLES && !animating; i++)
        animating = eng.rip[i].live;
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.msg_colour = C_INK;
        ui.redraw_head = 1;
    }
    {
        static uint32_t head_at;
        if (now - head_at >= 250u) {         /* the load figures, four times a second */
            head_at = now;
            ui.redraw_head = 1;
        }
    }
    if (ui.redraw_head) {
        ui.redraw_head = 0;
        draw_head();
    }
    if (animating || ui.redraw_page) {
        ui.redraw_page = 0;
        if (MASTER_VIEW)
            draw_master();
        else
            draw_page();
    }
    if (ui.redraw_cards) {
        ui.redraw_cards = 0;
        draw_cards();
    }
}

#ifdef PLAT_HOST
/* expect WHAT VALUE: notes (all sounds), notesN (sound N), played (a bit for each sound that has played), voices, mode, sel, octave, dirty, running, ripples
 * (travelling now), load_peak (tenths of %), x, y (selected object, world units), tempo, root, scale,
 * hN (selected field's handle N x1000), uN (selected sound's parameter N x1000), page (shown, from 0),
 * pnotesN, kicksN (page N from 1: notes started, kicks taken), pmode, px (the shown page's mode and x),
 * type (the selected slot's type, -1 empty), mtype (its motion), msize, preset (the page's last preset), epage,
 * peak (the output's peak since the last look, x1000), audible (1: that peak is above 0.01), fields, sounds (on
 * the page shown) */
int app_expect(const char *what, int *got)
{
    int i;
    if (!strcmp(what, "notes"))
        *got = (int)notes_total;
    else if (!strncmp(what, "notes", 5) && what[5] >= '0' && what[5] < '0' + G8_PAGE_SOUNDS && !what[6])
        *got = (int)CUR.notes[what[5] - '0'];
    else if (!strcmp(what, "played")) {
        *got = 0;
        for (i = 0; i < G8_PAGE_SOUNDS; i++)
            *got |= (CUR.notes[i] != 0) << i;
    } else if (!strcmp(what, "voices"))
        *got = voices_now;
    else if (!strcmp(what, "page"))
        *got = set.page;
    else if (!strncmp(what, "pnotes", 6) && what[6] >= '1' && what[6] < '1' + G8_PAGES && !what[7]) {
        *got = 0;
        for (i = 0; i < G8_PAGE_SOUNDS; i++)
            *got += (int)eng.page[what[6] - '1'].notes[i];
    } else if (!strncmp(what, "kicks", 5) && what[5] >= '1' && what[5] < '1' + G8_PAGES && !what[6])
        *got = (int)eng.kicks[what[5] - '1'];
    else if (!strcmp(what, "pmode"))
        *got = mp.slot[set.page].mode;
    else if (!strcmp(what, "px"))
        *got = (int)mp.slot[set.page].x;
    else if (!strcmp(what, "mode"))
        *got = set.mode;
    else if (!strcmp(what, "type"))
        *got = IS_SOUND(set.sel) ? PATCH.sound[SOUND_OF(set.sel)].type : PATCH.field[set.sel].type;
    else if (!strcmp(what, "mtype"))
        *got = obj_motion(set.sel)->type;
    else if (!strcmp(what, "msize"))
        *got = (int)(obj_motion(set.sel)->size + 0.5f);
    else if (!strcmp(what, "preset"))
        *got = set.preset[set.page];
    else if (!strcmp(what, "epage"))
        *got = set.epage % edit_pages(set.sel);
    else if (!strcmp(what, "peak") || !strcmp(what, "audible")) {
        *got = what[0] == 'a' ? out_peak > 10u : (int)out_peak;
        out_peak = 0;
    } else if (!strcmp(what, "fields") || !strcmp(what, "sounds")) {
        *got = 0;
        for (i = 0; i < (what[0] == 'f' ? G8_PAGE_FIELDS : G8_PAGE_SOUNDS); i++)
            *got += what[0] == 'f' ? PATCH.field[i].type >= 0 : PATCH.sound[i].type >= 0;
    }
    else if (!strcmp(what, "sel"))
        *got = set.sel;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "running"))
        *got = set.running;
    else if (!strcmp(what, "ripples")) {
        *got = 0;
        for (i = 0; i < G8_RIPPLES; i++)
            *got += CUR.rip[i].live;
    } else if (!strcmp(what, "load_peak"))
        *got = (int)load_peak_all;
    else if (!strcmp(what, "x") || !strcmp(what, "y"))
        *got = (int)*obj_xy(set.sel, what[0] == 'y');
    else if (!strcmp(what, "tempo"))
        *got = (int)(mp.tempo + 0.5f);
    else if (!strcmp(what, "root"))
        *got = mp.root;
    else if (!strcmp(what, "scale"))
        *got = mp.scale;
    else if (what[0] == 'h' && what[1] >= '0' && what[1] < '0' + G8_MAX_HANDLES && !what[2] && !IS_SOUND(set.sel))
        *got = (int)(PATCH.field[set.sel].hnd[what[1] - '0'] * 1000.0f + 0.5f);
    else if (what[0] == 'u' && what[1] >= '0' && what[1] < '0' + G8_MAX_PARAMS && !what[2] && IS_SOUND(set.sel))
        *got = (int)(PATCH.sound[SOUND_OF(set.sel)].u[what[1] - '0'] * 1000.0f + 0.5f);
    else
        return 0;
    return 1;
}
#endif
