/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* GENER8-FM1: Gener8 on the FM-1. Instruments placed on a master canvas, each
 * with a canvas of its own: SELECT picks an object, K1..K4 turn the four
 * values the knob page shows, and the buttons pick the layer (role) or page of
 * knobs. GLO goes into the selected instrument's own canvas and back out.
 * LFO moves things. Holding GLO and turning ALGORITHM makes something or
 * changes what it is: an instrument's or a sound's voice, a field's type within
 * its role, or a new one on a layer's + slot. PRESETS loads a canvas, a preset
 * or a saved patch; SAVE saves the canvas as a patch (held, PRESETS picks which
 * slot). On the master ALGORITHM zooms, inside an instrument it steps to the
 * next one. PLAY plays and stops; REC is kept for recording. The engine is
 * core/ (master.c, page.c, fx.c), compiled apart; this file is the screen, the
 * controls and the audio interrupt's glue. Part of
 * fm1-base's unity build (device/unity.c, host/plat_host.c), after the
 * platform: gfx.c and announce.c are in scope. */
#include <stddef.h>

#include "field.h"
#include "fields/pulse.h"
#include "fields/visuals.h"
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

/* each instrument its own hue, so the eye can follow which one played and where its ripple goes */
static const uint16_t INST_COLOUR[G8_INSTRUMENTS] = {
    RGB(243, 233, 216), RGB(255, 122, 102), RGB(98, 176, 255),  RGB(170, 222, 92),
    RGB(238, 120, 200), RGB(250, 236, 120), RGB(120, 230, 210), RGB(255, 170, 90),
    RGB(186, 150, 255), RGB(140, 200, 140), RGB(255, 140, 150), RGB(130, 190, 230),
    RGB(220, 200, 150), RGB(200, 120, 255), RGB(160, 230, 255), RGB(230, 160, 200),
};
/* and within one, each sound */
static const uint16_t SOUND_COLOUR[G8_PAGE_SOUNDS] = {
    RGB(243, 233, 216), RGB(255, 122, 102), RGB(98, 176, 255), RGB(170, 222, 92),
};

/* ------------------------------------------------------- knob pages --- */
/* A knob page is a layer of the canvas shown (one role) or a set of values.
 * The buttons on the right pick the layer: SEL the key (on the master also the
 * tempo, inside an instrument its map), ENV a sound's envelope, LFO motion
 * (again: breathing), FX the effects. HOME places things, EDIT turns the
 * selected object's own values (again: its next four), ARP and SEQ go to the
 * generators and transformers. A layer that can hold more ends its list with a
 * + slot: on the master HOME and EDIT add an instrument, inside they add a
 * sound; ARP, SEQ and FX add a field of their role, SEL inside adds a map. On
 * the master an instrument's EDIT and ENV turn its first sound. GLO is not a
 * knob page: tapped it goes in and out of an instrument, held it makes ALGORITHM
 * choose what the selected thing is. */
enum { M_PLACE, M_EDIT, M_ENV, M_GEN, M_TRANS, M_MAP, M_LFO, M_BREATHE, M_FX, NMODES };

static const struct {
    const char *name;
    uint8_t button;
} MODE[NMODES] = {
    [M_PLACE] = {"PLACE", B_HOME}, [M_EDIT] = {"EDIT", B_EDIT},  [M_ENV] = {"ENVELOPE", B_ENV},
    [M_GEN] = {"GENERATORS", B_ARP}, [M_TRANS] = {"TRANSFORM", B_SEQ}, [M_MAP] = {"MAP + KEY", B_SEL},
    [M_LFO] = {"MOTION", B_LFO},   [M_BREATHE] = {"BREATHE", B_LFO}, [M_FX] = {"FX", B_FX},
};

/* the two views: the master canvas, and one instrument's own */
enum { V_MASTER, V_INST };
#define MV (set.view == V_MASTER)

/* objects. On the master: its fields first, then the instruments. Inside an instrument: its fields, then its
 * sounds. */
#define MF G8_MASTER_FIELDS
#define PF G8_PAGE_FIELDS
#define MOBJ (MF + G8_INSTRUMENTS)
#define IOBJ (PF + G8_PAGE_SOUNDS)
#define NOBJ (MV ? MOBJ : IOBJ)
#define SEL (MV ? set.msel : set.sel)

/* ------------------------------------------------------------- settings --- */
/* The settings: the controls, which patch is loaded, and which of the saved patches there are. The canvas itself is
 * saved as a patch (below), never here. Another magic loads the defaults. */
#define SET_MAGIC 0x47384D37u            /* "G8M7" */
#define SET_MAGIC_M6 0x47384D36u         /* "G8M6": the same, from when there were five presets, INIT the last */
#define M6_PRESETS 5
#define NUSER APP_USER_PATCHES
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t mode;                        /* knob page shown */
    uint8_t view;                        /* V_* */
    uint8_t msel;                        /* the object selected on the master */
    uint8_t sel;                         /* and inside the instrument */
    uint8_t inst;                        /* the instrument shown inside, and the one the keys play */
    uint8_t key_sound;                   /* its sound the keys play */
    uint8_t running;
    uint8_t epage;                       /* EDIT's page of four values */
    uint8_t zoom;                        /* the master's: 0 all of it, 1 a quarter, 2 closer */
    uint8_t preset;                      /* the canvas loaded: a preset (< G8_NPRESETS), else saved patch
                                          * preset - G8_NPRESETS */
    uint8_t rsv;
    uint16_t user_len[NUSER];            /* each saved patch's length in bytes; 0: that slot is empty */
} settings_t;
typedef char settings_fit[sizeof(settings_t) <= PLAT_STORE_MAX && G8_NPRESETS + NUSER < 256 ? 1 : -1];
static settings_t set;
static uint8_t set_dirty;

/* --------------------------------------------------------------- engine --- */
static g8_master_patch mp;               /* the canvas: what the controls edit and the engine plays */
static g8_master eng;                    /* the audio interrupt's */
static PLAT_POOL g8_work work;           /* the engine's big buffers and the buses' lines */
#define PATCH (mp.inst[set.inst])        /* the instrument shown inside */
#define CUR (eng.page[set.inst])         /* and its engine, for the screen */

/* Changes the render makes itself at the start of a block, so it never plays half of one: the whole canvas
 * replaced (a preset), or an object's type. The controls fill in the request and set req_kind last; the render
 * clears it. A saved patch is read from the flash by the main loop, which the render must not race: REQ_HOLD stops
 * everything and holds the render silent (held) until the main loop has the new canvas in place and lets it go. */
enum { REQ_NONE, REQ_PRESET, REQ_TYPE, REQ_HOLD };
static volatile uint8_t req_kind, req_view, req_inst, req_obj;
static volatile int8_t req_type;
static volatile float req_x, req_y;      /* where a new instrument or master field goes */
static volatile uint8_t held;            /* the render is held silent: the main loop is replacing the canvas */

/* key notes from the main loop to the render: one writer, one reader */
#define EVQ 32u
static volatile uint32_t evq[EVQ];
static volatile uint32_t evq_head, evq_tail;
static volatile uint8_t keys_to;         /* the sound MIDI in plays */
static volatile uint8_t keys_inst;       /* and of which instrument */

static void ev_push(int32_t note, uint32_t vel, int on, int sound)
{
    uint32_t h = evq_head;
    if (h - evq_tail >= EVQ)
        return;                          /* full: the render is far behind; drop it */
    evq[h % EVQ] = (uint32_t)note | vel << 8 | (uint32_t)(on != 0) << 16 | (uint32_t)sound << 20 |
                   (uint32_t)set.inst << 24;
    evq_head = h + 1u;
}

static void play(uint32_t e)
{
    int sound = (int)(e >> 20 & 15u);
    g8_page *pg = &eng.page[(e >> 24) % G8_INSTRUMENTS];
    float note = (float)(e & 0x7Fu);
    if (held)
        return;                          /* (the canvas is being replaced) */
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
            play(d1 | d2 << 8 | 1u << 16 | (uint32_t)keys_to << 20 | (uint32_t)keys_inst << 24);
        else if (st == 0x80u || st == 0x90u)
            play(d1 | (uint32_t)keys_to << 20 | (uint32_t)keys_inst << 24);
    }
}

/* the render's own cost, on plat_ticks24's clock: average and peak in tenths of a percent of a block's time */
static volatile uint32_t load_avg_q8;    /* average, x256 */
static volatile uint32_t load_peak;      /* the highest since the screen last took it */
static volatile uint32_t load_peak_all;  /* the highest since boot */
/* The governor: how many voices may sound at once, from what the last blocks cost. Over 80 % of a block it takes
 * voices away, quickly over 90 %; under 65 % for a while it gives them back, one at a time */
#define GOV_MIN 4
static uint8_t gov_limit = G8_MASTER_VOICES;
static uint16_t gov_calm, gov_wait;
/* each part's share of a block (fields and notes, voices, sustained sounds, mix, buses), tenths of %, x256 */
static volatile uint32_t part_q8[G8_PROF_N];

static uint32_t prof_clock(void) { return plat_ticks24(); }

/* the second core runs the master's buses, a block behind, while the first makes the block */
static uint8_t two_cores;
static void bus_job(uint32_t arg)
{
    (void)arg;
    g8_fx_job(&work);
}
static int cpu2_run(void) { return plat_cpu2_on() && plat_cpu2_run(bus_job, 0); }
static int cpu2_wait(void) { return plat_cpu2_wait(); }

static void govern(uint32_t cost, uint32_t budget)
{
    int i, active = g8_pool_active(&eng.pool), lim = gov_limit < active ? gov_limit : active;
    for (i = 0; i < G8_PROF_N; i++) {
        uint32_t c = work.prof[i] * 1000u / (budget ? budget : 1u);
        part_q8[i] = part_q8[i] - (part_q8[i] >> 6) + (c << 2);
        work.prof[i] = 0;
    }
    if (gov_wait)
        gov_wait--;
    if (cost > 900u && !gov_wait) {
        gov_limit = (uint8_t)(lim - 2 > GOV_MIN ? lim - 2 : GOV_MIN);
        gov_calm = 0;
        gov_wait = 4;
    } else if (cost > 800u && !gov_wait) {
        gov_limit = (uint8_t)(lim - 1 > GOV_MIN ? lim - 1 : GOV_MIN);
        gov_calm = 0;
        gov_wait = 8;
    } else if (cost < 650u) {
        if (++gov_calm >= 86u && gov_limit < G8_MASTER_VOICES) {   /* half a second calm: one more */
            gov_limit++;
            gov_calm = 0;
        }
    } else {
        gov_calm = 0;
    }
    g8_pool_limit(&eng.pool, gov_limit);
}
static volatile int32_t voices_now;
static volatile uint32_t notes_total;
static volatile uint32_t out_peak;       /* the output's peak since the last look, x1000 */

/* the first sound of instrument i, or -1 */
static int lead(int i)
{
    int j;
    for (j = 0; j < G8_PAGE_SOUNDS; j++)
        if (mp.inst[i].sound[j].type >= 0)
            return j;
    return -1;
}

/* a type for an object of an instrument's canvas, as GLO held and ALGORITHM ask: a field or sound of that type in
 * its slot, where it was, or none */
static void set_type(g8_patch *p, int o, int type)
{
    if (o < PF) {
        g8_field *f = &p->field[o];
        float x = f->type >= 0 ? f->x : 0.0f, y = f->type >= 0 ? f->y : 0.0f;
        if (type < 0)
            f->type = -1;
        else
            g8_patch_field(p, o, type, (uint8_t)(1 + o), x, y);
    } else {
        int i = o - PF;
        g8_sound *s = &p->sound[i];
        float x = s->type >= 0 ? s->x : 0.0f, y = s->type >= 0 ? s->y : 0.0f;
        float size = s->type >= 0 ? s->size : G8_UNITY_SIZE;
        if (type < 0)
            s->type = -1;
        else {
            g8_patch_sound(p, i, type, (uint8_t)(101 + i), x, y, 0);
            s->size = size;
        }
    }
}

/* a type for an object of the master: a master field, or an instrument (its first sound's type; none clears it) */
static void set_master_type(int o, int type)
{
    if (o < MF) {
        g8_field *f = &mp.field[o];
        float x = f->type >= 0 ? f->x : req_x, y = f->type >= 0 ? f->y : req_y;
        g8_master_stop_field(&eng, o);
        if (type < 0)
            f->type = -1;
        else
            g8_master_field(&mp, o, type, x, y);
    } else {
        int i = o - MF, j = lead(i);
        g8_page_stop(&eng.page[i]);
        if (type < 0)
            g8_patch_clear(&mp.inst[i]);
        else if (j >= 0)
            set_type(&mp.inst[i], PF + j, type);
        else {
            g8_patch *p = g8_inst_new(&mp, i, req_x, req_y);
            g8_patch_sound(p, 0, type, 101, 0.0f, 0.0f, 0);
        }
    }
}

static void requests(void)               /* audio interrupt, before the block */
{
    uint8_t k = req_kind;
    if (k == REQ_PRESET) {
        g8_master_stop(&eng);
        g8_preset_load(&mp, req_type);
    } else if (k == REQ_TYPE) {
        if (req_view == V_MASTER)
            set_master_type(req_obj, req_type);
        else {
            if (req_obj >= PF)
                g8_page_stop_sound(&eng.page[req_inst], req_obj - PF);
            else
                g8_page_stop(&eng.page[req_inst]);   /* a field's own state belongs to its type */
            set_type(&mp.inst[req_inst], req_obj, req_type);
        }
    } else if (k == REQ_HOLD) {
        g8_master_stop(&eng);
        held = 1;
    }
    if (k)
        req_kind = REQ_NONE;
}

static float mix_l[APP_BLOCK], mix_r[APP_BLOCK];
static float gain_now;                   /* glides to MASTER: no step at a block's edge */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), i, j, cost, budget, total = 0;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    while (evq_tail != evq_head) {
        play(evq[evq_tail % EVQ]);
        evq_tail = evq_tail + 1u;
    }
    midi_in();
    requests();
    if (held) {                          /* the canvas is being replaced: silence */
        for (i = 0; i < 2u * n; i++)
            lr[i] = 0;
        return;
    }
    eng.running = set.running;
    g8_master_render(&eng, mix_l, mix_r, n);
    for (i = 0; i < n; i++) {
        float a = mix_l[i] < 0.0f ? -mix_l[i] : mix_l[i], b = mix_r[i] < 0.0f ? -mix_r[i] : mix_r[i];
        uint32_t q = (uint32_t)((a > b ? a : b) * 1000.0f);
        if (q > out_peak)
            out_peak = q;
        gain_now += (gain - gain_now) * 0.004f;
        lr[2 * i] = (int32_t)(mix_l[i] * gain_now);
        lr[2 * i + 1] = (int32_t)(mix_r[i] * gain_now);
    }
    voices_now = g8_pool_active(&eng.pool);
    for (i = 0; i < G8_INSTRUMENTS; i++)
        for (j = 0; j < G8_PAGE_SOUNDS; j++)
            total += eng.page[i].notes[j];
    notes_total = total;
    /* tenths of a percent of the time this block lasts */
    budget = n * (uint32_t)(PLAT_TICKS_PER_US * 1000000u / 44100u);
    cost = (plat_ticks24() - t0) * 1000u / (budget ? budget : 1u);
    load_avg_q8 = load_avg_q8 - (load_avg_q8 >> 6) + (cost << 2);   /* ~64-block average (1/64 of cost x256) */
    if (cost > load_peak)
        load_peak = cost;
    if (cost > load_peak_all)
        load_peak_all = cost;
    govern(cost, budget);
}

void app_panic(void)
{
    evq_tail = evq_head;
    g8_master_silence(&eng);
}

/* ------------------------------------------------------- the objects --- */
/* each object of the view shown: a field (the master's or the instrument's), an instrument (on the master), or a
 * sound (inside one) */
static int is_field(int o) { return o < (MV ? MF : PF); }

static g8_field *fld(int o)
{
    if (!is_field(o))
        return 0;
    return MV ? &mp.field[o] : &PATCH.field[o];
}

static int inst_of(int o) { return MV && !is_field(o) ? o - MF : -1; }

/* a sound: inside, the slot's; on the master, an instrument's first */
static g8_sound *snd(int o)
{
    int i = inst_of(o), j;
    if (is_field(o))
        return 0;
    if (!MV)
        return &PATCH.sound[o - PF];
    j = lead(i);
    return j < 0 ? 0 : &mp.inst[i].sound[j];
}

static const g8_field_type *ftype(int o)
{
    const g8_field *f = fld(o);
    return f && f->type >= 0 ? g8_field_types[f->type] : 0;
}

static int obj_exists(int o)
{
    if (is_field(o))
        return fld(o)->type >= 0;
    if (MV)
        return g8_inst_live(&mp, inst_of(o));
    return PATCH.sound[o - PF].type >= 0;
}

/* what a layer's + slot adds (add_kind): a field of a role (G8_ROLE_*), a sound or instrument, or nothing */
enum { ADD_NONE = -1, ADD_SOUND = G8_NROLES };
static int add_kind(int mode);
static int is_add(int o, int mode);

static uint16_t obj_colour(int o)
{
    const g8_field_type *t = ftype(o);
    if (!obj_exists(o)) {
        int k = add_kind(set.mode);
        return is_add(o, set.mode) && k < ADD_SOUND ? ROLE_COLOUR[k] : C_INK_DIM;
    }
    if (t)
        return ROLE_COLOUR[t->role];
    return MV ? INST_COLOUR[inst_of(o)] : SOUND_COLOUR[o - PF];
}

static g8_motion *obj_motion(int o)
{
    if (is_field(o))
        return &fld(o)->mot;
    return MV ? &mp.place[o - MF].mot : &PATCH.sound[o - PF].mot;
}

static float *obj_xy(int o, int y)
{
    if (is_field(o))
        return y ? &fld(o)->y : &fld(o)->x;
    if (MV)
        return y ? &mp.place[o - MF].y : &mp.place[o - MF].x;
    return y ? &PATCH.sound[o - PF].y : &PATCH.sound[o - PF].x;
}

/* the canvas's half width and height: the master is four pages' area */
static float half_w(void) { return MV ? G8_MASTER_W * 0.5f : G8_PAGE_W * 0.5f; }
static float half_h(void) { return MV ? G8_MASTER_H * 0.5f : G8_PAGE_H * 0.5f; }

/* which types a slot may hold: the master has no maps; an instrument's effects are its own (inserts), the buses
 * being shared are the master's */
static int type_ok(int field, int t)
{
    const g8_field_type *ft;
    if (!field || t < 0)
        return 1;
    ft = g8_field_types[t];
    return MV ? ft->role != G8_ROLE_MAP : !ft->bus;
}

/* What a layer's + slot adds: a field of a role, a sound (inside) or an instrument (on the master), or nothing */
static int add_kind(int mode)
{
    switch (mode) {
    case M_PLACE:
    case M_EDIT:
        return ADD_SOUND;
    case M_GEN:
        return G8_ROLE_GENERATOR;
    case M_TRANS:
        return G8_ROLE_TRANSFORMER;
    case M_FX:
        return G8_ROLE_FX;
    case M_MAP:
        return MV ? ADD_NONE : G8_ROLE_MAP;
    default:
        return ADD_NONE;
    }
}

/* the layer's + slot: the first empty slot of the kind it adds, or -1 (none, or every slot full) */
static int add_slot(int mode)
{
    int k = add_kind(mode), o, lo, hi;
    if (k == ADD_NONE)
        return -1;
    lo = k == ADD_SOUND ? (MV ? MF : PF) : 0;
    hi = k == ADD_SOUND ? NOBJ : (MV ? MF : PF);
    for (o = lo; o < hi; o++)
        if (!obj_exists(o))
            return o;
    return -1;
}

/* an empty slot selected in a layer that adds that kind: a + slot, where something new will be made */
static int is_add(int o, int mode)
{
    int k = add_kind(mode);
    return !obj_exists(o) && k != ADD_NONE && (k == ADD_SOUND) != is_field(o);
}

/* which objects a knob page's SELECT steps through (its + slot apart: obj_next) */
static int obj_in_mode(int o, int mode)
{
    const g8_field_type *t = ftype(o);
    if (!obj_exists(o))
        return 0;
    switch (mode) {
    case M_PLACE:
    case M_EDIT:
    case M_LFO:
    case M_BREATHE:
        return !t || t->role != G8_ROLE_MAP;
    case M_ENV:
        return !t;
    case M_GEN:
        return t && t->role == G8_ROLE_GENERATOR;
    case M_TRANS:
        return t && t->role == G8_ROLE_TRANSFORMER;
    case M_MAP:
        return t && t->role == G8_ROLE_MAP;
    case M_FX:
        return t && t->role == G8_ROLE_FX;
    default:
        return 0;
    }
}

/* The next object in the knob page's list, dir +1 or -1: its objects in slot order, then its + slot, round again;
 * -1 if the list is empty. From an object not in the list, the first (or last) */
static int obj_next(int from, int dir, int mode)
{
    int list[MOBJ + 1], n = 0, o, i, at = -1, add = add_slot(mode);
    for (o = 0; o < NOBJ; o++)
        if (obj_in_mode(o, mode))
            list[n++] = o;
    if (add >= 0)
        list[n++] = add;
    if (!n)
        return -1;
    for (i = 0; i < n; i++)
        if (list[i] == from || (is_add(from, mode) && list[i] == add))
            at = i;
    if (at < 0)
        return list[dir > 0 ? 0 : n - 1];
    return list[(at + dir + n) % n];
}

/* the objects of a layer, + slot included: whether o is one */
static int obj_listed(int o, int mode) { return obj_in_mode(o, mode) || (is_add(o, mode) && add_slot(mode) >= 0); }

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
    static const uint32_t SCALE_[] = {1u, 10u, 100u, 1000u};
    uint32_t s = SCALE_[dec], x;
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

/* what a + slot makes, by the kind its layer adds */
static const char *kind_name(int k)
{
    static const char *const N[G8_NROLES + 1] = {"GENERATOR", "TRANSFORM", "EFFECT", "MAP", "VOICE"};
    return k < 0 ? "" : N[k];
}

static void obj_name(int o, char *b)
{
    const g8_field_type *t = ftype(o);
    b[0] = 0;
    if (is_add(o, set.mode)) {
        int k = add_kind(set.mode);
        text_cat(b, "+ ");
        text_cat(b, k == ADD_SOUND ? (MV ? "INSTRUMENT" : "SOUND") : kind_name(k));
    } else if (is_field(o)) {
        if (t)
            text_cat(b, t->name);
        else {
            text_cat(b, "FIELD ");
            uint_cat(b, (uint32_t)o + 1u);
            text_cat(b, " EMPTY");
        }
    } else if (MV) {
        int i = inst_of(o), j = lead(i);
        text_cat(b, "I");
        uint_cat(b, (uint32_t)i + 1u);
        text_cat(b, " ");
        text_cat(b, j < 0 ? "EMPTY" : g8_sound_types[mp.inst[i].sound[j].type]->name);
    } else if (PATCH.sound[o - PF].type >= 0) {
        text_cat(b, g8_sound_types[PATCH.sound[o - PF].type]->name);
        text_cat(b, " ");
        uint_cat(b, (uint32_t)(o - PF) + 1u);
    } else {
        text_cat(b, "SOUND ");
        uint_cat(b, (uint32_t)(o - PF) + 1u);
        text_cat(b, " EMPTY");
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
       K_MTYPE, K_MBEATS, K_MSIZE, K_MSHAPE, K_BREATHE, K_BBEATS, K_STEP };

/* cycle lengths in beats that motion steps through */
static const uint8_t BEATS[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128};
#define NBEATS ((int)sizeof BEATS)

/* EDIT's pages of four: a sound's values before its envelope, or a field's handles, then a sequencer's steps */
static int edit_pages(int o)
{
    const g8_sound *s = snd(o);
    const g8_field_type *t = ftype(o);
    if (s && s->type >= 0) {
        int n = g8_sound_types[s->type]->env;
        return n > 4 ? (n + 3) / 4 : 1;
    }
    return t && t->steps ? 1 + G8_STEPS / 4 : 1;
}

typedef struct {
    uint8_t what;
    uint8_t idx;
} knob;

static knob knob_of(int k)
{
    knob n = {K_NONE, 0};
    int o = SEL;
    const g8_field_type *t = ftype(o);
    switch (set.mode) {
    case M_PLACE:
        if (!obj_exists(o))
            break;
        n.what = k == 0 ? K_X : k == 1 ? K_Y : k == 2 ? K_SIZE : !t ? K_REACH : K_HANDLE;
        if (n.what == K_HANDLE && !t->nhandles)
            n.what = K_NONE;
        break;
    case M_EDIT:
    case M_GEN:
    case M_TRANS:
    case M_ENV:
    case M_FX:
        if (!obj_exists(o))
            break;
        if (!t) {
            const g8_sound_type *st = g8_sound_types[snd(o)->type];
            int i = set.mode == M_ENV ? st->env + k : (set.epage % edit_pages(o)) * 4 + k;
            if (i < (set.mode == M_ENV ? st->nparams : st->env))
                n.what = K_PARAM, n.idx = (uint8_t)i;
        } else if (set.mode == M_EDIT && t->steps && set.epage % edit_pages(o)) {
            n.what = K_STEP, n.idx = (uint8_t)((set.epage % edit_pages(o) - 1) * 4 + k);
        } else if (k < t->nhandles) {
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
    case M_MAP:   /* the key everywhere; on the master the tempo and seed, inside the map's pitch range */
        n.what = k == 0 ? K_ROOT : k == 1 ? K_SCALE : MV ? (k == 2 ? K_TEMPO : K_SEED) : (k == 2 ? K_PLO : K_PHI);
        break;
    }
    return n;
}

/* the instrument's map whose y axis sets pitch: the topmost */
static g8_field *pitch_map(int *axis)
{
    int i, a;
    for (i = PF - 1; i >= 0; i--) {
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
                                    "SEED", "MOTION", "BEATS", "", "", "BREATHE", "BEATS"};
    static const char *const SIZE_L[G8_NMOTIONS] = {"", "RADIUS", "AMOUNT", "REACH", "LENGTH", "SIZE"};
    static const char *const SHAPE_L[G8_NMOTIONS] = {"", "PHASE", "", "ANGLE", "SWING", "RATIO"};
    b[0] = 0;
    if (n.what == K_STEP) {
        text_cat(b, "STEP ");
        uint_cat(b, n.idx + 1u);
    } else if (n.what == K_HANDLE)
        text_cat(b, ftype(SEL)->handle[n.idx].label);
    else if (n.what == K_PARAM)
        text_cat(b, g8_sound_types[snd(SEL)->type]->params[n.idx].label);
    else if (n.what == K_MSIZE)
        text_cat(b, SIZE_L[obj_motion(SEL)->type]);
    else if (n.what == K_MSHAPE)
        text_cat(b, SHAPE_L[obj_motion(SEL)->type]);
    else
        text_cat(b, L[n.what]);
}

/* the type a slot holds, or the one asked for and not made yet; -1 for none */
static int slot_type(int o)
{
    if (req_kind == REQ_TYPE && req_view == set.view && req_obj == o && (MV || req_inst == set.inst))
        return req_type;
    if (!obj_exists(o))
        return -1;
    return is_field(o) ? fld(o)->type : snd(o)->type;
}

static float *obj_size(int o)
{
    if (is_field(o))
        return &fld(o)->w;
    return MV ? &mp.place[o - MF].size : &PATCH.sound[o - PF].size;
}

static float *obj_reach(int o) { return MV ? &mp.place[o - MF].reach : &PATCH.sound[o - PF].reach; }

/* the largest a field may be: the master's span its canvas */
static float field_max(void) { return MV ? 3200.0f : 1600.0f; }

/* the value as text, and where it sits in its range (0..1) for the bar */
static float knob_value(knob n, char *b)
{
    int o = SEL, ax;
    g8_field *pm;
    b[0] = 0;
    switch (n.what) {
    case K_X:
    case K_Y: {
        float v = *obj_xy(o, n.what == K_Y), half = n.what == K_Y ? half_h() : half_w();
        int_text((int32_t)(v < 0.0f ? v - 0.5f : v + 0.5f), b);
        return (v + half) / (2.0f * half);
    }
    case K_SIZE: {
        float s = *obj_size(o);
        uint_text((uint32_t)(s + 0.5f), b);
        return is_field(o) ? (s - 40.0f) / (field_max() - 40.0f) : (s - 12.0f) / 84.0f;
    }
    case K_REACH: {
        float r = *obj_reach(o);
        b[0] = 'x';
        fixed_text(r, 1, b + 1);
        return r / 24.0f;
    }
    case K_HANDLE: {
        const g8_field_type *t = ftype(o);
        const float *h = fld(o)->hnd;
        if (t->handle[n.idx].text)
            t->handle[n.idx].text(h, b);
        else {
            uint_text((uint32_t)(h[n.idx] * 100.0f + 0.5f), b);
            text_cat(b, "%");
        }
        return h[n.idx];
    }
    case K_PARAM: {
        const g8_sound *s = snd(o);
        param_text(&g8_sound_types[s->type]->params[n.idx], s->u[n.idx], b);
        return s->u[n.idx];
    }
    case K_STEP: {   /* a scale degree from the sound's own note, or a rest */
        int v = g8_field_steps(fld(o))[n.idx];
        if (v < -G8_STEP_RANGE || v > G8_STEP_RANGE) {
            text_cat(b, "REST");
            return 0.0f;
        }
        if (v > 0)
            text_cat(b, "+");
        int_text(v, b + (v > 0));
        return (float)(v + G8_STEP_RANGE + 1) / (float)(2 * G8_STEP_RANGE + 1);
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
    case K_SEED:
        uint_text(mp.seed, b);
        return (float)(mp.seed % 100u) / 99.0f;
    }
    return 0.0f;
}

/* the master's view of its canvas: the camera's centre and scale (screen pixels a world unit) */
static const float ZOOM[3] = {0.15f, 0.3f, 0.6f};
static float cam_x, cam_y;

static void knob_turn(knob n, int32_t d)
{
    int o = SEL, ax;
    float fd = (float)d;
    g8_field *pm;
    switch (n.what) {
    case K_X:
    case K_Y: {
        float *v = obj_xy(o, n.what == K_Y), half = n.what == K_Y ? half_h() : half_w();
        *v = g8_clampf(*v + 8.0f * fd, -half, half);
        break;
    }
    case K_SIZE:
        if (!is_field(o))
            *obj_size(o) = g8_clampf(*obj_size(o) + 2.0f * fd, 12.0f, 96.0f);
        else {
            g8_field *f = fld(o);
            float k = f->w + (f->w >= 800.0f ? 16.0f : 8.0f) * fd;
            k = g8_clampf(k, 40.0f, field_max());
            if (ftype(o)->shape == G8_SHAPE_RECT)
                f->h = g8_clampf(f->h * k / f->w, 24.0f, field_max());
            else
                f->h = k;
            f->w = k;
        }
        break;
    case K_REACH:
        *obj_reach(o) = g8_clampf(*obj_reach(o) + 0.25f * fd, 0.0f, 24.0f);
        break;
    case K_HANDLE:
        fld(o)->hnd[n.idx] = g8_clampf(fld(o)->hnd[n.idx] + 0.02f * fd, 0.0f, 1.0f);
        break;
    case K_PARAM:
        snd(o)->u[n.idx] = g8_clampf(snd(o)->u[n.idx] + 0.01f * fd, 0.0f, 1.0f);
        break;
    case K_STEP: {   /* a rest below the lowest degree */
        int8_t *st = &g8_field_steps(fld(o))[n.idx];
        int32_t v = *st < -G8_STEP_RANGE || *st > G8_STEP_RANGE ? -G8_STEP_RANGE - 1 : *st;
        v += d;
        v = v < -G8_STEP_RANGE - 1 ? -G8_STEP_RANGE - 1 : v > G8_STEP_RANGE ? G8_STEP_RANGE : v;
        *st = (int8_t)(v < -G8_STEP_RANGE ? G8_REST : v);
        break;
    }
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
    set.view = V_MASTER;
    set.msel = MF;                       /* the first instrument */
    set.sel = PF;                        /* and its first sound */
    set.inst = 0;
    set.key_sound = 0;
    set.running = 1;
    set.epage = 0;
    set.zoom = 1;
    set.preset = G8_PRESET_CHOIR;
    set.rsv = 0;
    for (i = 0; i < NUSER; i++)
        set.user_len[i] = 0;
}

static int motion_ok(const g8_motion *m)
{
    return m->type < G8_NMOTIONS && m->beats >= 0.25f && m->beats <= 256.0f && m->size >= 0.0f && m->size <= 400.0f &&
           m->shape >= 0.0f && m->shape <= 1.0f && m->breathe >= 0.0f && m->breathe <= 1.0f &&
           m->breathe_beats >= 0.25f && m->breathe_beats <= 256.0f;
}

/* a field within a canvas half w x h, at most `most` across */
static int field_ok(const g8_field *f, float w, float h, float most)
{
    int j;
    if (f->type < 0)
        return 1;
    if (f->type >= g8_nfield_types || !(f->w > 0.0f && f->w <= most && f->h > 0.0f && f->h <= most) ||
        !(f->x >= -w && f->x <= w && f->y >= -h && f->y <= h) || !motion_ok(&f->mot))
        return 0;
    for (j = 0; j < G8_MAX_HANDLES; j++)
        if (!(f->hnd[j] >= 0.0f && f->hnd[j] <= 1.0f))
            return 0;
    return 1;
}

static int inst_ok(const g8_patch *p)
{
    int i, j;
    for (i = 0; i < PF; i++)
        if (!field_ok(&p->field[i], 400.0f, 240.0f, 1600.0f))
            return 0;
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

/* a whole canvas as the controls may leave it */
static int canvas_ok(void)
{
    int i;
    if (mp.root > 11 || mp.scale >= (uint8_t)g8_nscales || !(mp.tempo >= 20.0f && mp.tempo <= 300.0f))
        return 0;
    for (i = 0; i < MF; i++)
        if (!field_ok(&mp.field[i], 800.0f, 480.0f, 3200.0f))
            return 0;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        const g8_place *pl = &mp.place[i];
        if (!(pl->x >= -800.0f && pl->x <= 800.0f && pl->y >= -480.0f && pl->y <= 480.0f && pl->size >= 12.0f &&
              pl->size <= 96.0f && pl->reach >= 0.0f && pl->reach <= 24.0f) || !motion_ok(&pl->mot) ||
            !inst_ok(&mp.inst[i]))
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------ saved patches --- */
/* A saved patch is the canvas's bytes up to the end of its last instrument with a sound (the rest is empty
 * instruments, cleared on loading), cut into objects of PLAT_STORE_MAX: a canvas of few instruments takes one or
 * two. The settings keep each one's length, 0 for an empty slot. */
typedef char patch_fits[sizeof(g8_master_patch) <= APP_USER_PARTS * PLAT_STORE_MAX ? 1 : -1];

static uint32_t canvas_len(void)
{
    int i, last = -1;
    for (i = 0; i < G8_INSTRUMENTS; i++)
        if (g8_inst_live(&mp, i))
            last = i;
    return (uint32_t)(offsetof(g8_master_patch, inst) + (size_t)(last + 1) * sizeof(g8_patch));
}

static uint32_t part_len(uint32_t len, uint32_t k)
{
    uint32_t off = k * PLAT_STORE_MAX;
    return off >= len ? 0u : len - off < PLAT_STORE_MAX ? len - off : PLAT_STORE_MAX;
}

static int settings_save(void) { return plat_store_save(OBJ_SETTINGS, &set, sizeof set) ? -1 : 0; }

/* the canvas into slot u (main loop): 0, -8 no room in the flash (nothing written), -1 failed */
static int user_save(int u)
{
    uint32_t len = canvas_len(), k, need = 0;
    int room = plat_store_room();
    for (k = 0; k < APP_USER_PARTS; k++)
        need += part_len(len, k) > 0;
    if (room >= 0 && room < (int)need)
        return -8;
    for (k = 0; k < APP_USER_PARTS; k++)   /* (an empty part drops what a longer patch left there) */
        if (plat_store_save(OBJ_USER0 + (uint32_t)(u * APP_USER_PARTS) + k, (const uint8_t *)&mp + k * PLAT_STORE_MAX,
                            part_len(len, k)))
            return -1;
    set.user_len[u] = (uint16_t)len;
    set.preset = (uint8_t)(G8_NPRESETS + u);
    return settings_save();
}

/* slot u into the canvas (main loop, the render held or not started): 0, or -1 and the canvas left to be replaced */
static int user_read(int u)
{
    uint32_t len = set.user_len[u], k, n;
    if (!len || len > sizeof mp)
        return -1;
    g8_master_clear(&mp);
    for (k = 0; (n = part_len(len, k)) > 0; k++)
        if (plat_store_load(OBJ_USER0 + (uint32_t)(u * APP_USER_PARTS) + k, (uint8_t *)&mp + k * PLAT_STORE_MAX, n) !=
            (int)n)
            return -1;
    return canvas_ok() ? 0 : -1;
}

static int settings_ok(void)
{
    int i;
    if (set.magic != SET_MAGIC || set.octave < -2 || set.octave > 2 || set.mode >= NMODES || set.view > V_INST ||
        set.msel >= MOBJ || set.sel >= IOBJ || set.inst >= G8_INSTRUMENTS || set.key_sound >= G8_PAGE_SOUNDS ||
        set.epage > G8_STEPS / 4 || set.zoom > 2 || set.preset >= G8_NPRESETS + NUSER)
        return 0;
    for (i = 0; i < NUSER; i++)
        if (set.user_len[i] > sizeof mp)
            return 0;
    return 1;
}

/* boot: the settings, then the canvas they were left on: a saved patch, or a preset (the first if that fails) */
static void settings_load(void)
{
    int got = plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set;
    if (got && set.magic == SET_MAGIC_M6) {   /* the presets added since go before INIT: INIT and the saved move up */
        set.magic = SET_MAGIC;
        if (set.preset >= M6_PRESETS)
            set.preset = (uint8_t)(set.preset - M6_PRESETS + G8_NPRESETS);
        else if (set.preset == M6_PRESETS - 1)
            set.preset = G8_PRESET_INIT;
    }
    if (!got || !settings_ok())
        settings_defaults();
    if (set.preset >= G8_NPRESETS) {
        if (user_read(set.preset - G8_NPRESETS) == 0)
            return;
        set.preset = G8_PRESET_CHOIR;
        set.view = V_MASTER;
    }
    g8_preset_load(&mp, set.preset);
}

void app_init(void)
{
    g8_math_init();
    settings_load();
    work.clock = prof_clock;
    if (plat_cpu2_set(1) == 0) {   /* else one core: the buses run on this one */
        two_cores = 1;
        work.cpu2_run = cpu2_run;
        work.cpu2_wait = cpu2_wait;
    }
    g8_master_init(&eng, &mp, APP_SR, &work);
    eng.running = set.running;
    keys_to = set.key_sound;
    keys_inst = set.inst;
}

/* -------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint16_t msg_colour;
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t seen[G8_PAGE_SOUNDS];
    float swell[G8_PAGE_SOUNDS];         /* each sound's swell after a note, 1 falling to 0 */
    uint32_t iseen[G8_INSTRUMENTS];
    float iswell[G8_INSTRUMENTS];        /* each instrument's swell on the master after its notes */
    uint32_t peak_shown, peak_until;     /* the peak, held a second on the screen */
    uint8_t redraw_head, redraw_page, redraw_cards;
    uint8_t glo_down, glo_turned;        /* GLO held, and ALGORITHM turned meanwhile (no going in or out then) */
    uint8_t save_down;                   /* SAVE held: PRESETS picks the slot */
    int8_t save_to;                      /* the slot SAVE writes to, -1 none */
    uint32_t leave_until;                /* unsaved changes: a second turn of PRESETS before this leaves them */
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

static void ui_say_dim(const char *a, const char *b)
{
    ui.msg_colour = C_INK_DIM;
    app_say(a, b);
}

/* while GLO is held, what ALGORITHM does stays on the screen */
static void glo_msg_hold(void)
{
    if (ui.glo_down)
        ui.msg_until = plat_ms() + 600000u;
}

static void say_obj(void)
{
    char t[16];
    obj_name(SEL, t);
    ui.msg_colour = obj_colour(SEL);
    app_say(t, MODE[set.mode].name);
}

/* the keys play instrument i's sound j (its first, if j has none) */
static void keys_on(int i, int j)
{
    set.inst = (uint8_t)i;
    if (j < 0 || mp.inst[i].sound[j].type < 0)
        j = lead(i);
    set.key_sound = (uint8_t)(j < 0 ? 0 : j);
    keys_to = set.key_sound;
    keys_inst = set.inst;
}

static void select_obj(int o)
{
    if (o < 0 || o == SEL)
        return;
    if (MV) {
        set.msel = (uint8_t)o;
        if (inst_of(o) >= 0 && obj_exists(o))
            keys_on(inst_of(o), -1);
    } else {
        set.sel = (uint8_t)o;
        if (!is_field(o))
            keys_on(set.inst, o - PF);
    }
    ui.redraw_cards = ui.redraw_page = 1;
}

/* the selection after a view or canvas changes: one of the knob page's objects, if there is one */
static void fit_selection(void)
{
    int o;
    if (!obj_listed(SEL, set.mode) && (o = obj_next(SEL, 1, set.mode)) >= 0) {
        if (MV)
            set.msel = (uint8_t)o;
        else
            set.sel = (uint8_t)o;
    }
}

/* into instrument i's own canvas */
static void enter(int i)
{
    char t[8] = "I";
    set.view = V_INST;
    set.inst = (uint8_t)i;
    set.sel = (uint8_t)(PF + (lead(i) < 0 ? 0 : lead(i)));
    fit_selection();
    keys_on(i, set.sel >= PF ? set.sel - PF : -1);
    uint_cat(t, (uint32_t)i + 1u);
    ui.msg_colour = INST_COLOUR[i];
    {
        char u[16];
        obj_name(SEL, u);
        app_say(t, u);
    }
    ui.redraw_cards = ui.redraw_page = ui.redraw_head = 1;
}

/* ------------------------------------------------- what a thing is --- */
/* GLO held, ALGORITHM turns what the selected slot is: an instrument's voice (its first sound's type), a sound's, or
 * a field's type within its role; on a + slot it makes one, of its layer's kind. Before the first type: none, which
 * removes it. The render makes the change, between blocks */
static int type_kind(int o)
{
    int t = slot_type(o);
    if (!is_field(o))
        return ADD_SOUND;
    if (t >= 0)
        return g8_field_types[t]->role;
    return is_add(o, set.mode) ? add_kind(set.mode) : ADD_NONE;
}

static int type_fits(int o, int kind, int t)
{
    return !is_field(o) || (type_ok(1, t) && (int)g8_field_types[t]->role == kind);
}

static const char *type_name(int o, int t)
{
    return t < 0 ? "NONE" : is_field(o) ? g8_field_types[t]->name : g8_sound_types[t]->name;
}

static void type_turn(int32_t d)
{
    int o = SEL, f = is_field(o), kind = type_kind(o), nt = f ? g8_nfield_types : g8_nsound_types;
    int cur = slot_type(o), t = cur;
    if (kind == ADD_NONE || (f && kind == ADD_SOUND)) {
        ui_say_dim("ALGORITHM", "NOTHING TO MAKE");
        return;
    }
    if (req_kind != REQ_NONE)
        return;                          /* the last change is still on its way */
    do   /* the next type this slot may hold, or none */
        t += d > 0 ? 1 : -1;
    while (t >= 0 && t < nt && !type_fits(o, kind, t));
    if (t < -1 || t >= nt || t == cur)
        return;
    req_view = set.view;
    req_inst = set.inst;
    req_obj = (uint8_t)o;
    req_type = (int8_t)t;
    req_x = MV ? g8_clampf(cam_x, -half_w(), half_w()) : 0.0f;
    req_y = MV ? g8_clampf(cam_y, -half_h(), half_h()) : 0.0f;
    req_kind = REQ_TYPE;
    if (!f && t >= 0) {                  /* the keys play what was made */
        if (MV)
            keys_on(inst_of(o), -1);
        else {
            set.key_sound = (uint8_t)(o - PF);
            keys_to = set.key_sound;
        }
    }
    set_dirty = 1;
    ui.redraw_cards = ui.redraw_page = 1;
    ui.msg_colour = t >= 0 && f ? ROLE_COLOUR[kind] : MV && !f ? INST_COLOUR[inst_of(o)] : C_INK;
    app_say(kind == ADD_SOUND ? "VOICE" : kind_name(kind), type_name(o, t));
    glo_msg_hold();
}

/* GLO: into the selected instrument, or back out to the master */
static void glo(void)
{
    if (!MV) {
        set.view = V_MASTER;
        set.msel = (uint8_t)(MF + set.inst);
        fit_selection();
        ui.msg_colour = C_INK;
        app_say("MASTER", MODE[set.mode].name);
        ui.redraw_cards = ui.redraw_page = ui.redraw_head = 1;
        return;
    }
    if (inst_of(SEL) >= 0 && obj_exists(SEL)) {
        enter(inst_of(SEL));
        return;
    }
    ui_say_dim("GLO", inst_of(SEL) >= 0 ? "HOLD + TURN ALGORITHM" : "PICK AN INSTRUMENT");
}

/* ALGORITHM inside an instrument: the next or previous one that has a sound */
static void inst_step(int32_t d)
{
    int i = set.inst, k;
    for (k = 0; k < G8_INSTRUMENTS; k++) {
        i = (i + (d > 0 ? 1 : -1) + G8_INSTRUMENTS) % G8_INSTRUMENTS;
        if (g8_inst_live(&mp, i)) {
            enter(i);
            return;
        }
    }
}

/* ALGORITHM on the master: the zoom */
static void zoom_step(int32_t d)
{
    static const char *const Z[3] = {"ALL", "HALF", "CLOSE"};
    int32_t z = (int32_t)set.zoom + (d > 0 ? 1 : -1);
    set.zoom = (uint8_t)(z < 0 ? 0 : z > 2 ? 2 : z);
    ui.msg_colour = C_INK;
    app_say("ZOOM", Z[set.zoom]);
    ui.redraw_page = 1;
}

static void mode_select(int m)
{
    char t[16];
    if (m == M_LFO && set.mode == M_LFO)
        m = M_BREATHE;                   /* LFO again: breathing */
    if (m == M_EDIT && set.mode == M_EDIT)
        set.epage = (uint8_t)((set.epage + 1u) % (uint32_t)edit_pages(SEL));   /* EDIT again: its next four */
    else if (m == M_EDIT)
        set.epage = 0;
    set.mode = (uint8_t)m;
    if (!obj_listed(SEL, m)) {           /* a layer's button picks one of that layer's objects, or its + slot */
        int o = obj_next(SEL, 1, m);
        if (o >= 0)
            select_obj(o);
    }
    ui.redraw_cards = ui.redraw_page = 1;
    if ((m == M_FX || m == M_GEN || m == M_TRANS) && !obj_listed(SEL, m)) {
        ui.msg_colour = ROLE_COLOUR[m == M_FX ? G8_ROLE_FX : m == M_GEN ? G8_ROLE_GENERATOR : G8_ROLE_TRANSFORMER];
        app_say(MODE[m].name, "FULL");
    } else if (m == M_MAP) {
        ui.msg_colour = C_MAP;
        app_say(MV ? "KEY + TEMPO" : MODE[m].name, "");
    } else if (m == M_EDIT && edit_pages(SEL) > 1) {
        obj_name(SEL, t);
        ui.msg_colour = obj_colour(SEL);
        {
            char u[12] = "EDIT ";
            uint_cat(u, set.epage + 1u);
            text_cat(u, "/");
            uint_cat(u, (uint32_t)edit_pages(SEL));
            app_say(t, u);
        }
    } else {
        say_obj();
    }
}

/* The canvases PRESETS steps through: the presets, then the saved patches there are */
static int canvas_listed(int c)
{
    return c < G8_NPRESETS || (c < G8_NPRESETS + NUSER && set.user_len[c - G8_NPRESETS]);
}

static void canvas_name(int c, char *b)
{
    b[0] = 0;
    if (c < G8_NPRESETS) {
        text_cat(b, g8_preset_names[c]);
        return;
    }
    text_cat(b, "USER ");
    uint_cat(b, (uint32_t)(c - G8_NPRESETS) + 1u);
}

/* a new canvas in place: start from the master's first instrument */
static void canvas_fresh(void)
{
    char t[16];
    set.view = V_MASTER;
    set.msel = MF;
    set.inst = 0;
    set.key_sound = 0;
    keys_to = 0;
    keys_inst = 0;
    set_dirty = 0;
    fit_selection();
    canvas_name(set.preset, t);
    ui.msg_colour = C_INK;
    app_say(set.preset < G8_NPRESETS ? "PRESET" : "PATCH", t);
    ui.redraw_cards = ui.redraw_page = ui.redraw_head = 1;
}

/* a saved patch asked for: read once the render holds still (main loop, each frame) */
static int8_t user_pending = -1;
static void user_pending_load(void)
{
    if (user_pending < 0 || !held)
        return;
    if (user_read(user_pending)) {
        g8_preset_load(&mp, G8_PRESET_INIT);
        set.preset = G8_PRESET_INIT;
    }
    user_pending = -1;
    held = 0;
    canvas_fresh();
}

/* PRESETS: the next or previous canvas, a preset or a saved patch, with its tempo and key. With changes not saved,
 * the first turn only warns; another within three seconds leaves them */
static void preset_step(int32_t d)
{
    int c = set.preset, k;
    uint32_t now = plat_ms();
    if (req_kind != REQ_NONE || user_pending >= 0)
        return;                          /* the last change is still on its way */
    if (set_dirty && now >= ui.leave_until) {
        ui.leave_until = now + 3000u;
        ui.msg_colour = C_WARN;
        app_say("NOT SAVED", "TURN AGAIN: LEAVE");
        return;
    }
    ui.leave_until = 0;
    for (; d; d += d > 0 ? -1 : 1)       /* a listed canvas a detent */
        for (k = 0; k < G8_NPRESETS + NUSER; k++) {
            c = (c + (d > 0 ? 1 : -1) + G8_NPRESETS + NUSER) % (G8_NPRESETS + NUSER);
            if (canvas_listed(c))
                break;
        }
    set.preset = (uint8_t)c;
    if (c < G8_NPRESETS) {
        req_type = (int8_t)c;
        req_kind = REQ_PRESET;
        canvas_fresh();
    } else {
        user_pending = (int8_t)(c - G8_NPRESETS);
        req_kind = REQ_HOLD;             /* user_pending_load reads it once the render is held */
    }
}

/* SAVE: the slot it writes to unless PRESETS picks another while it is held: the saved patch loaded, else the
 * first empty slot (-1: none) */
static int save_default(void)
{
    int u;
    if (set.preset >= G8_NPRESETS)
        return set.preset - G8_NPRESETS;
    for (u = 0; u < NUSER; u++)
        if (!set.user_len[u])
            return u;
    return -1;
}

static void say_save_to(void)
{
    char t[16];
    if (ui.save_to < 0) {
        ui_say_dim("SAVE TO", "NO EMPTY SLOT");
        return;
    }
    canvas_name(G8_NPRESETS + ui.save_to, t);
    text_cat(t, set.user_len[ui.save_to] ? " REPLACE" : " EMPTY");
    ui.msg_colour = C_INK;
    app_say("SAVE TO", t);
    ui.msg_until = plat_ms() + 600000u;  /* while SAVE is held */
}

/* SAVE let go: the canvas into the slot chosen */
static void save_now(void)
{
    char t[16];
    int rc;
    ui.msg_colour = C_INK;
    if (ui.save_to < 0) {
        ui_say_dim("SAVE", "HOLD + TURN PRESETS");
        return;
    }
    if (req_kind != REQ_NONE || user_pending >= 0) {
        ui_say_dim("SAVE", "BUSY: AGAIN");
        return;
    }
    rc = user_save(ui.save_to);
    canvas_name(G8_NPRESETS + ui.save_to, t);
    if (rc == 0) {
        set_dirty = 0;
        app_say("SAVED", t);
    } else {
        ui.msg_colour = C_WARN;
        app_say("SAVE FAILED", rc == -8 ? "FLASH FULL" : t);
    }
    ui.redraw_head = 1;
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
    user_pending_load();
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
        if (!(btn & bit) && (ui.btn & bit)) {    /* let go: GLO goes in or out unless ALGORITHM turned; SAVE saves */
            if (k == B_GLO) {
                ui.glo_down = 0;
                ui.msg_until = plat_ms() + 1300u;
                if (!ui.glo_turned)
                    glo();
            } else if (k == B_SAVE) {
                ui.save_down = 0;
                ui.msg_until = plat_ms() + 1300u;
                save_now();
            }
            continue;
        }
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        for (m = 0; m < NMODES; m++)
            if (MODE[m].button == k)
                break;
        if (m < NMODES)
            mode_select((int)m);
        else if (k == B_GLO) {           /* held: ALGORITHM picks what the selected thing is */
            int kd = type_kind(SEL);
            char t[24];
            ui.glo_down = 1;
            ui.glo_turned = 0;
            t[0] = 0;
            if (kd != ADD_NONE && (kd == ADD_SOUND) != is_field(SEL)) {
                text_cat(t, "TURN: ");
                text_cat(t, kd == ADD_SOUND ? "VOICE" : kind_name(kd));
                ui.msg_colour = obj_colour(SEL);
                app_say("ALGORITHM", t);
                glo_msg_hold();
            }
        }
        else if (k == B_OCTDN)
            octave_step(-1);
        else if (k == B_OCTUP)
            octave_step(1);
        else if (k == B_PLAY) {
            set.running = !set.running;
            ui.msg_colour = C_INK;
            app_say(set.running ? "PLAY" : "STOP", "");
        } else if (k == B_SAVE) {        /* held: PRESETS picks the slot; let go: saved */
            ui.save_down = 1;
            ui.save_to = (int8_t)save_default();
        } else {
            ui.msg_colour = C_INK_DIM;
            app_say(BTN_NAME[k], "EMPTY");
        }
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {    /* SELECT: the next object in this layer */
        int o = SEL;
        int32_t i, steps = e < 0 ? -e : e;
        for (i = 0; i < steps; i++) {
            int nx = obj_next(o, e < 0 ? -1 : 1, set.mode);
            if (nx >= 0)
                o = nx;
        }
        select_obj(o);
        say_obj();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {      /* ALGORITHM: GLO held, what the selected thing is; else the zoom, or the
                                              * next instrument */
        if (ui.glo_down) {
            ui.glo_turned = 1;
            type_turn(e);
        } else if (MV)
            zoom_step(e);
        else
            inst_step(e);
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {    /* PRESETS: SAVE held, the slot it saves to; else a canvas */
        if (ui.save_down) {
            int u = ui.save_to < 0 ? 0 : ui.save_to;
            u = ((u + (e > 0 ? 1 : -1)) % NUSER + NUSER) % NUSER;
            ui.save_to = (int8_t)u;
            say_save_to();
        } else {
            preset_step(e);
        }
    }
    for (k = 0; k < 4u; k++) {               /* K1..K4: the four values of the knob page shown */
        knob n;
        char l[16], v[16];
        if (!(e = plat_enc((int)(EN_K1 + k))) || req_kind == REQ_PRESET)
            continue;
        n = knob_of((int)k);
        if (n.what == K_NONE)
            continue;
        knob_turn(n, e);
        set_dirty = 1;
        ui.redraw_cards = ui.redraw_page = 1;
        knob_label(n, l);
        knob_value(n, v);
        ui.msg_colour = set.mode == M_MAP ? C_MAP : obj_colour(SEL);
        app_say(l, v);
    }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | 1u << MODE[set.mode].button | (MV ? 0u : 1u << B_GLO) | (set_dirty ? 1u << B_SAVE : 0u) |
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
#define SCALE 0.3f                       /* screen pixels a world unit inside: 800 x 480 fills 240 x 144 */

/* the view being drawn: its scale and the world point at the screen's centre */
static float vs = SCALE, vcx, vcy;

static int32_t sx(float x)
{
    float v = (x - vcx) * vs;
    return 120 + (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f));
}
static int32_t sy(float y)
{
    float v = (y - vcy) * vs;
    return PAGE_H / 2 - (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f));
}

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

static void draw_ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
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
    int32_t x = 6;
    cv_begin(240, HEAD_H, C_BG);
    if (now < ui.msg_until) {
        x = cv_text(6, 4, &FONT_B, ui.msg[0], ui.msg_colour);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_INK);
    } else {
        if (!MV) {                       /* inside: which instrument */
            t[0] = 'I';
            t[1] = 0;
            uint_cat(t, (uint32_t)set.inst + 1u);
            x = cv_text(6, 7, &FONT_XS, t, INST_COLOUR[set.inst]) + 6;
        }
        obj_name(SEL, t);
        x = cv_text(x, 4, &FONT_B, t, obj_colour(SEL));
        cv_text(x + 8, 7, &FONT_XS, MV && set.mode == M_MAP ? "KEY + TEMPO" : MODE[set.mode].name, C_INK_DIM);
        load_text(load_avg_q8 >> 8, t);
        load_text(ui.peak_shown, u);
        text_cat(t, " / ");
        text_cat(t, u);
        text_cat(t, "%");
        cv_text(234 - text_w(&FONT_XS, t), 7, &FONT_XS, t, ui.peak_shown > 900u ? C_WARN : C_INK_DIM);
    }
    cv_rect(0, HEAD_H - 2, 240, 2, set.mode == M_MAP ? C_MAP : obj_colour(SEL));
    cv_blit(0, 0);
}

/* the pulse as Gener8 draws it: its steps round the rim, the hits lit, turning a step each sixteenth */
static void draw_pulse(const g8_field *f, int32_t cx, int32_t cy, int32_t r, uint16_t c, uint32_t step)
{
    int n = g8_pulse_length(f->hnd), k = g8_pulse_hits(f->hnd), j;
    if (r < 6)
        return;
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

/* the musical time and seed the view shown moves by */
static uint32_t view_seed(void) { return MV ? mp.seed : PATCH.seed; }
static uint32_t view_tick(void) { return MV ? eng.tick : CUR.tick; }
static float view_tfrac(void) { return MV ? eng.tfrac : CUR.tfrac; }

/* where an object is now, its motion applied, as the engine places it */
static void obj_pose(int o, float *x, float *y, float *w, float *h)
{
    float dx, dy, sc;
    const g8_motion *m = obj_motion(o);
    uint32_t id = is_field(o) ? fld(o)->id : MV ? mp.place[o - MF].id : PATCH.sound[o - PF].id;
    g8_motion_at(m, view_seed(), id, view_tick(), view_tfrac(), &dx, &dy, &sc);
    *x = *obj_xy(o, 0) + dx;
    *y = *obj_xy(o, 1) + dy;
    if (is_field(o)) {
        *w = fld(o)->w * sc;
        *h = fld(o)->h * sc;
    } else {
        *w = *h = *obj_size(o) * sc;
    }
}

/* the selected object's path over one cycle of its motion, faint dots */
static void draw_path(int o)
{
    const g8_motion *m = obj_motion(o);
    float hx = *obj_xy(o, 0), hy = *obj_xy(o, 1);
    uint32_t period = (uint32_t)(m->beats * (float)G8_PPQ), i;
    uint32_t id = is_field(o) ? fld(o)->id : MV ? mp.place[o - MF].id : PATCH.sound[o - PF].id;
    if (m->type == G8_MOT_NONE)
        return;
    if (m->type == G8_MOT_DRIFT)
        period = (uint32_t)(m->beats * (float)G8_PPQ * 4.0f);   /* a while of its wandering */
    for (i = 0; i < 48u; i++) {
        float dx, dy, sc;
        g8_motion_at(m, view_seed(), id, view_tick() + period / 48u * i, view_tfrac(), &dx, &dy, &sc);
        cv_pset(sx(hx + dx), sy(hy + dy), mix(C_BG, obj_colour(o), 120u));
    }
    disc(sx(hx), sy(hy), 1, mix(C_BG, obj_colour(o), 160u));   /* its home */
}

/* a field's own state (a flock's birds), as the engine left it, or 0: the slot is the field's place in its view */
static const void *field_state(int i)
{
    return g8_state_find(&work, MV ? (uint8_t)G8_OWNER_MASTER : (uint8_t)(CUR.base + 1), (uint8_t)i);
}

/* the steps of a Turing machine's register round the rim, the ones lit */
static void draw_turing(const g8_field *f, const void *st, int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    uint32_t reg;
    int n = g8_turing_reg(st, f->hnd, &reg), j;
    for (j = 0; j < n && r >= 6; j++) {
        float a = (float)j / (float)n;
        int32_t px = cx + (int32_t)(g8_sin_turns(a) * (float)(r - 4)), py = cy - (int32_t)(g8_cos_turns(a) * (float)(r - 4));
        if ((reg >> j) & 1u)
            disc(px, py, 1, c);
        else
            cv_pset(px, py, mix(C_BG, c, 90u));
    }
}

/* cells across a field's rectangle, a row each, a bit a column, row 0 at the top */
static void draw_cells(int cols, int rows, const uint16_t *r16, const uint32_t *r32, int32_t x0, int32_t y0,
                       int32_t pw, int32_t ph, uint16_t c)
{
    int row, col;
    if (cols <= 0 || rows <= 0)
        return;
    for (row = 0; row < rows; row++)
        for (col = 0; col < cols; col++) {
            uint32_t bits = r16 ? r16[row] : r32[row];
            int32_t ax = x0 + pw * col / cols, bx = x0 + pw * (col + 1) / cols;
            int32_t ay = y0 + ph * row / rows, by = y0 + ph * (row + 1) / rows;
            if ((bits >> col) & 1u)
                cv_rect(ax + 1, ay + 1, bx - ax - 1 > 0 ? bx - ax - 1 : 1, by - ay - 1 > 0 ? by - ay - 1 : 1, c);
        }
}

/* what a generator that simulates or unfolds shows of itself, if it has started */
static void draw_life(int i, const g8_field_type *ft, float x, float y, float w, float h, uint16_t c)
{
    const g8_field *f = fld(i);
    const void *st = field_state(i);
    int32_t pw = (int32_t)(w * vs), ph = (int32_t)(h * vs), r = pw / 2;
    uint16_t dim = mix(C_BG, c, 120u);
    if (!st)
        return;
    if (ft == &g8_field_turing) {
        draw_turing(f, st, sx(x), sy(y), r, c);
    } else if (ft == &g8_field_grid) {
        int cols;
        const uint16_t *rows;
        int n = g8_grid_cells(st, &cols, &rows);
        draw_cells(cols, n, rows, 0, sx(x) - pw / 2, sy(y) - ph / 2, pw, ph, dim);
    } else if (ft == &g8_field_automaton) {
        int cols;
        const uint32_t *rows;
        int n = g8_automaton_rows(st, &cols, &rows);
        draw_cells(cols, n, 0, rows, sx(x) - pw / 2, sy(y) - ph / 2, pw, ph, dim);
    } else if (ft == &g8_field_pendulum) {
        float a1, a2, l = (float)r * 0.45f;
        if (g8_pendulum_arms(st, &a1, &a2)) {   /* angles from straight down, y down on the screen */
            int32_t x1 = sx(x) + (int32_t)(g8_sin_turns(a1 / G8_TAU) * l), y1 = sy(y) + (int32_t)(g8_cos_turns(a1 / G8_TAU) * l);
            int32_t x2 = x1 + (int32_t)(g8_sin_turns(a2 / G8_TAU) * l), y2 = y1 + (int32_t)(g8_cos_turns(a2 / G8_TAU) * l);
            cv_line(sx(x), sy(y), x1, y1, dim);
            cv_line(x1, y1, x2, y2, dim);
            disc(x1, y1, 1, c);
            disc(x2, y2, 2, c);
        }
    } else if (ft == &g8_field_flock) {
        const float *bx, *by;
        int n = g8_flock_boids(st, f->hnd, &bx, &by), j;
        for (j = 0; j < n; j++)
            disc(sx(x + bx[j] * w * 0.5f), sy(y + by[j] * w * 0.5f), 1, c);
    } else if (ft == &g8_field_plinko) {
        float xy[24];
        int n = g8_plinko_balls(st, xy, 12), j;
        int32_t br = (int32_t)(4.0f * vs + 0.5f);
        for (j = 0; j < n; j++)
            disc(sx(x + xy[2 * j]), sy(y + xy[2 * j + 1]), br < 1 ? 1 : br, c);
    }
}

/* a triangle's outline, apex up, its corners on a circle r across from its centre */
static void tri_outline(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dx = (int32_t)((float)r * 0.8660254f), dy = r / 2;
    cv_line(cx, cy - r, cx + dx, cy + dy, c);
    cv_line(cx + dx, cy + dy, cx - dx, cy + dy, c);
    cv_line(cx - dx, cy + dy, cx, cy - r, c);
}

extern const g8_field_type g8_field_probability;

/* a short name in the middle of a field that has no picture of its own */
static const char *field_tag(const g8_field_type *t)
{
    static char b[4];
    if (t == &g8_field_probability)
        return "%";
    b[0] = t->name[0];
    b[1] = t->name[1];
    b[2] = t->name[2];
    b[3] = 0;
    return b;
}

/* the fields of the view shown, lowest layer first */
static void draw_fields(int n, int editing)
{
    uint32_t step = view_tick() / (G8_PPQ / 4u);
    int i;
    for (i = 0; i < n; i++) {
        const g8_field *f = fld(i);
        const g8_field_type *ft;
        uint16_t c;
        float x, y, w, h;
        int sel = SEL == i && editing;
        if (f->type < 0)
            continue;
        ft = g8_field_types[f->type];
        c = ROLE_COLOUR[ft->role];
        obj_pose(i, &x, &y, &w, &h);
        if (ft->shape == G8_SHAPE_RECT) {
            int32_t pw = (int32_t)(w * vs), ph = (int32_t)(h * vs);
            frame(sx(x) - pw / 2, sy(y) - ph / 2, pw, ph, sel || set.mode == M_MAP ? c : mix(C_BG, c, 70u));
            draw_life(i, ft, x, y, w, h, c);
        } else if (ft->shape == G8_SHAPE_TRI) {
            int32_t r = (int32_t)(w * 0.5f * vs);
            tri_outline(sx(x), sy(y), r, sel ? c : mix(C_BG, c, 140u));
            if (sel)
                tri_outline(sx(x), sy(y), r - 1, c);
        } else {
            int32_t r = (int32_t)(w * 0.5f * vs);
            /* a bus's field is often bigger than the canvas: fainter, so it tints without hiding */
            disc(sx(x), sy(y), r, mix(C_BG, c, sel ? 40u : ft->bus ? 12u : 22u));
            draw_ring(sx(x), sy(y), r, sel ? c : mix(C_BG, c, 140u));
            if (sel)
                draw_ring(sx(x), sy(y), r - 1, c);
            if (ft->schedule == g8_field_pulse.schedule)
                draw_pulse(f, sx(x), sy(y), r, c, step);
            else if (ft == &g8_field_turing || ft == &g8_field_pendulum || ft == &g8_field_flock)
                draw_life(i, ft, x, y, w, h, c);
            else if (r < 120 && r > 8)
                cv_text(sx(x) - text_w(&FONT_XS, field_tag(ft)) / 2, sy(y) - 5, &FONT_XS, field_tag(ft),
                        mix(C_BG, c, 200u));
        }
    }
}

/* a sound's glyph: each type its own shape */
static void sound_glyph(int type, int32_t cx, int32_t cy, int32_t r, uint16_t fill)
{
    switch (g8_sound_types[type]->name[0]) {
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
}

/* a + slot's mark: a ring with a cross, where the new thing will appear */
static void draw_add(int32_t cx, int32_t cy)
{
    uint16_t c = obj_colour(SEL);
    draw_ring(cx, cy, 8, c);
    cv_rect(cx - 4, cy, 9, 1, c);
    cv_rect(cx, cy - 4, 1, 9, c);
}

/* the footer: voices in use, and the tempo and key */
static void draw_footer(void)
{
    static const char LETTER[G8_PROF_N] = {'N', 'V', 'S', 'M', 'B'};
    char t[40];
    int i;
    uint_text((uint32_t)voices_now, t);
    text_cat(t, "/");
    uint_cat(t, gov_limit);
    cv_text(8, PAGE_H - 13, &FONT_XS, t, gov_limit < G8_MASTER_VOICES ? C_WARN : C_INK_DIM);
    t[0] = 0;   /* where the render's time goes: each part's % of a block */
    for (i = 0; i < G8_PROF_N; i++) {
        char c[2] = {LETTER[i], 0};
        text_cat(t, c);
        uint_cat(t, (part_q8[i] >> 8) / 10u);
        text_cat(t, i + 1 < G8_PROF_N ? " " : "");
    }
    if (two_cores && plat_cpu2_on())   /* the buses' share is the second core's */
        text_cat(t, "*");
    cv_text(44, PAGE_H - 13, &FONT_XS, t, C_INK_DIM);
    t[0] = 0;
    text_cat(t, set.running ? "" : "STOP ");
    uint_cat(t, (uint32_t)(mp.tempo + 0.5f));
    text_cat(t, " ");
    text_cat(t, g8_note_names[mp.root]);
    text_cat(t, " ");
    text_cat(t, g8_scales[mp.scale].name);
    cv_text(232 - text_w(&FONT_XS, t), PAGE_H - 13, &FONT_XS, t, set.running ? C_INK_DIM : C_WARN);
}

static void draw_grid(void)
{
    int32_t gx, gy;
    cv_begin(240, PAGE_H, C_BG);
    for (gy = 12; gy < PAGE_H; gy += 24)
        for (gx = 12; gx < 240; gx += 24)
            cv_pset(gx, gy, C_FAINT);
}

/* an instrument's own canvas */
static void draw_page(void)
{
    uint32_t sample = CUR.sample;
    int32_t i;
    char t[16];
    int ax, editing = set.mode != M_MAP;
    g8_field *pm = pitch_map(&ax);
    vs = SCALE;
    vcx = vcy = 0.0f;
    draw_grid();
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
    draw_fields(PF, editing);
    for (i = 0; i < G8_RIPPLES; i++) {       /* ripples, fading as they spread */
        const g8_ripple *r = &CUR.rip[i];
        float rad;
        if (!r->live || r->emitter < 0)
            continue;
        rad = g8_page_ripple_radius(&CUR, sample - r->born);
        if (rad > r->max_r || rad < 0.0f)
            continue;
        draw_ring(sx(r->x), sy(r->y), (int32_t)(rad * SCALE),
             mix(C_BG, SOUND_COLOUR[r->emitter % G8_PAGE_SOUNDS],
                 (uint32_t)((1.0f - rad / r->max_r) * (0.35f + 0.65f * r->vel) * 230.0f)));
    }
    if ((set.mode == M_LFO || set.mode == M_BREATHE) && obj_exists(SEL))
        draw_path(SEL);
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {   /* sounds, each type its own shape, swelling as they play */
        const g8_sound *s = &PATCH.sound[i];
        float x, y, w, h, glow;
        int32_t r, cx, cy;
        uint16_t c = SOUND_COLOUR[i];
        if (s->type < 0)
            continue;
        obj_pose(PF + i, &x, &y, &w, &h);
        cx = sx(x);
        cy = sy(y);
        r = (int32_t)(w * 0.5f * SCALE + 0.5f) + (int32_t)(ui.swell[i] * 4.0f);
        /* a sustained sound glows as it fades in; any sound brightens with a note */
        glow = (g8_sound_types[s->type]->flags & G8_SOUND_SUSTAINED) ? CUR.srt[i].sus_level : 1.0f;
        sound_glyph(s->type, cx, cy, r, mix(C_BG, c, (uint32_t)((90.0f + 60.0f * glow) + ui.swell[i] * 106.0f)));
        if (SEL == PF + i && editing)
            draw_ring(cx, cy, r + 3, C_INK);
        else if (set.key_sound == i)
            draw_ring(cx, cy, r + 2, mix(C_BG, c, 90u));
    }
    if (is_add(SEL, set.mode))           /* a + slot: where the new thing will appear */
        draw_add(sx(0.0f), sy(0.0f));
    draw_footer();
    cv_blit(0, PAGE_Y);
}

/* the master's camera: all of it, or the selected object kept in view */
static void camera(void)
{
    float hw, hh, x, y, w, h;
    vs = ZOOM[set.zoom];
    if (set.zoom == 0) {
        vcx = vcy = cam_x = cam_y = 0.0f;
        return;
    }
    hw = 120.0f / vs;                        /* half the view, world units */
    hh = (float)(PAGE_H / 2) / vs;
    if (obj_exists(SEL)) {
        obj_pose(SEL, &x, &y, &w, &h);
        if (is_field(SEL) && w > 2.0f * hw)
            x = cam_x, y = cam_y;            /* a field wider than the view: no need to chase it */
        if (x < cam_x - hw * 0.7f)
            cam_x = x + hw * 0.7f;
        if (x > cam_x + hw * 0.7f)
            cam_x = x - hw * 0.7f;
        if (y < cam_y - hh * 0.7f)
            cam_y = y + hh * 0.7f;
        if (y > cam_y + hh * 0.7f)
            cam_y = y - hh * 0.7f;
    }
    cam_x = g8_clampf(cam_x, -G8_MASTER_W * 0.5f + hw, G8_MASTER_W * 0.5f - hw);
    cam_y = g8_clampf(cam_y, -G8_MASTER_H * 0.5f + hh, G8_MASTER_H * 0.5f - hh);
    vcx = cam_x;
    vcy = cam_y;
}

/* the master canvas: its fields, the instruments on it (each its first sound's shape, a dot for each other sound),
 * and their ripples */
static void draw_master(void)
{
    uint32_t sample = eng.sample;
    int32_t i, j;
    int editing = set.mode != M_MAP;
    camera();
    draw_grid();
    {   /* the canvas's edge */
        int32_t x0 = sx(-G8_MASTER_W * 0.5f), y0 = sy(G8_MASTER_H * 0.5f);
        frame(x0, y0, sx(G8_MASTER_W * 0.5f) - x0 + 1, sy(-G8_MASTER_H * 0.5f) - y0 + 1, C_FAINT);
    }
    draw_fields(MF, editing);
    for (i = 0; i < G8_MASTER_RIPPLES; i++) {
        const g8_ripple *r = &eng.rip[i];
        float rad;
        if (!r->live || r->emitter < 0)
            continue;
        rad = (float)(sample - r->born) * G8_RIPPLE_SPEED * mp.tempo / (60.0f * APP_SR);
        if (rad > r->max_r)
            continue;
        draw_ring(sx(r->x), sy(r->y), (int32_t)(rad * vs),
             mix(C_BG, INST_COLOUR[r->emitter % G8_INSTRUMENTS],
                 (uint32_t)((1.0f - rad / r->max_r) * (0.35f + 0.65f * r->vel) * 220.0f)));
    }
    if ((set.mode == M_LFO || set.mode == M_BREATHE) && obj_exists(SEL))
        draw_path(SEL);
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        const g8_patch *p = &mp.inst[i];
        int l = lead(i), o = MF + i, k = 0;
        float x, y, w, h, glow;
        int32_t r, cx, cy;
        uint16_t c = INST_COLOUR[i];
        if (l < 0)
            continue;
        obj_pose(o, &x, &y, &w, &h);
        cx = sx(x);
        cy = sy(y);
        r = (int32_t)(w * 0.5f * vs + 0.5f) + (int32_t)(ui.iswell[i] * 4.0f);
        if (r < 2)
            r = 2;
        glow = (g8_sound_types[p->sound[l].type]->flags & G8_SOUND_SUSTAINED) ? eng.page[i].srt[l].sus_level : 1.0f;
        sound_glyph(p->sound[l].type, cx, cy, r, mix(C_BG, c, (uint32_t)((90.0f + 60.0f * glow) + ui.iswell[i] * 106.0f)));
        for (j = l + 1; j < G8_PAGE_SOUNDS; j++) {   /* its other sounds, dots round it */
            if (p->sound[j].type < 0)
                continue;
            disc(cx + (int32_t)((float)(r + 4) * g8_sin_turns(0.125f + 0.25f * (float)k)),
                 cy - (int32_t)((float)(r + 4) * g8_cos_turns(0.125f + 0.25f * (float)k)), 1, c);
            k++;
        }
        if (SEL == o && editing)
            draw_ring(cx, cy, r + 3, C_INK);
        else if (set.inst == i)
            draw_ring(cx, cy, r + 2, mix(C_BG, c, 90u));
    }
    if (is_add(SEL, set.mode))           /* a + slot: where the new thing will appear */
        draw_add(sx(cam_x), sy(cam_y));
    draw_footer();
    cv_blit(0, PAGE_Y);
}

static void draw_cards(void)
{
    int32_t k;
    char l[16], v[16];
    uint16_t c = set.mode == M_MAP ? C_MAP : obj_colour(SEL);
    cv_begin(240, CARDS_H, C_BG);
    if (is_add(SEL, set.mode)) {             /* a + slot: how to make one */
        obj_name(SEL, l);
        cv_rect(4, 0, 232, 1, mix(C_BG, c, 120u));
        cv_text(8, 8, &FONT_S, l, c);
        cv_text(8, 34, &FONT_XS, "HOLD GLO, TURN ALGORITHM", C_INK_DIM);
        cv_blit(0, CARDS_Y);
        return;
    }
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
    {
        static uint8_t req_was;
        if (req_was && req_kind == REQ_NONE)   /* the render made a change asked for: show what it made */
            ui.redraw_cards = ui.redraw_page = ui.redraw_head = 1;
        req_was = req_kind;
    }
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
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        uint32_t n = 0, j;
        for (j = 0; j < G8_PAGE_SOUNDS; j++)
            n += eng.page[i].notes[j];
        if (n != ui.iseen[i]) {
            ui.iseen[i] = n;
            ui.iswell[i] = 1.0f;
        }
        if (ui.iswell[i] > 0.0f) {
            ui.iswell[i] = ui.iswell[i] > 0.05f ? ui.iswell[i] * 0.85f : 0.0f;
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
        if (MV)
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
/* expect WHAT VALUE: notes (all instruments), notesN (sound N of the instrument shown), inotesN (instrument N from
 * 1: its notes), hitsN (the master's hits on it), played (a bit for each sound of the instrument shown that has
 * played), voices, view (0 master, 1 inside), inst (from 0), mode, sel (in the view shown), octave, dirty, running,
 * ripples (travelling now in the view shown), load_peak (tenths of %), x, y (selected object, world units), tempo,
 * root, scale, hN (selected field's handle N x1000), uN (selected sound's parameter N x1000), type (the selected
 * slot's type, -1 empty), mtype (its motion), msize, preset, epage, zoom, peak (the output's peak since the last
 * look, x1000), audible (1: that peak is above 0.01), fields, sounds (in the view shown: on the master, sounds
 * counts instruments), saved (the saved patches there are), save_to (the slot SAVE writes to), stepN (the selected
 * field's step N, from 0; a rest is -128) */
int app_expect(const char *what, int *got)
{
    int i, o = SEL;
    if (!strcmp(what, "notes"))
        *got = (int)notes_total;
    else if (!strncmp(what, "notes", 5) && what[5] >= '0' && what[5] < '0' + G8_PAGE_SOUNDS && !what[6])
        *got = (int)CUR.notes[what[5] - '0'];
    else if ((!strncmp(what, "inotes", 6) || !strncmp(what, "hits", 4))) {
        int n = atoi(what + (what[0] == 'i' ? 6 : 4)) - 1;
        if (n < 0 || n >= G8_INSTRUMENTS)
            return 0;
        *got = 0;
        if (what[0] == 'h')
            *got = (int)eng.hits[n];
        else
            for (i = 0; i < G8_PAGE_SOUNDS; i++)
                *got += (int)eng.page[n].notes[i];
    } else if (!strcmp(what, "played")) {
        *got = 0;
        for (i = 0; i < G8_PAGE_SOUNDS; i++)
            *got |= (CUR.notes[i] != 0) << i;
    } else if (!strcmp(what, "voices"))
        *got = voices_now;
    else if (!strcmp(what, "view"))
        *got = set.view;
    else if (!strcmp(what, "inst"))
        *got = set.inst;
    else if (!strcmp(what, "mode"))
        *got = set.mode;
    else if (!strcmp(what, "type"))
        *got = slot_type(o);
    else if (!strcmp(what, "mtype"))
        *got = obj_motion(o)->type;
    else if (!strcmp(what, "msize"))
        *got = (int)(obj_motion(o)->size + 0.5f);
    else if (!strcmp(what, "preset"))
        *got = set.preset;
    else if (!strcmp(what, "saved")) {
        *got = 0;
        for (i = 0; i < NUSER; i++)
            *got += set.user_len[i] != 0;
    } else if (!strcmp(what, "save_to"))
        *got = ui.save_to;
    else if (!strcmp(what, "epage"))
        *got = set.epage % edit_pages(o);
    else if (!strcmp(what, "zoom"))
        *got = set.zoom;
    else if (!strcmp(what, "peak") || !strcmp(what, "audible")) {
        *got = what[0] == 'a' ? out_peak > 10u : (int)out_peak;
        out_peak = 0;
    } else if (!strcmp(what, "fields") || !strcmp(what, "sounds")) {
        *got = 0;
        for (i = 0; i < NOBJ; i++)
            if ((what[0] == 'f') == is_field(i))
                *got += obj_exists(i);
    } else if (!strncmp(what, "step", 4)) {
        const g8_field_type *t = ftype(o);
        int k = atoi(what + 4);
        if (!t || !t->steps || k < 0 || k >= G8_STEPS)
            return 0;
        *got = g8_field_steps_c(fld(o))[k];
    } else if (!strcmp(what, "sel"))
        *got = o;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "running"))
        *got = set.running;
    else if (!strcmp(what, "ripples")) {
        *got = 0;
        if (MV)
            for (i = 0; i < G8_MASTER_RIPPLES; i++)
                *got += eng.rip[i].live;
        else
            for (i = 0; i < G8_RIPPLES; i++)
                *got += CUR.rip[i].live;
    } else if (!strcmp(what, "load_peak"))
        *got = (int)load_peak_all;
    else if (!strcmp(what, "x") || !strcmp(what, "y"))
        *got = (int)*obj_xy(o, what[0] == 'y');
    else if (!strcmp(what, "tempo"))
        *got = (int)(mp.tempo + 0.5f);
    else if (!strcmp(what, "root"))
        *got = mp.root;
    else if (!strcmp(what, "scale"))
        *got = mp.scale;
    else if (what[0] == 'h' && what[1] >= '0' && what[1] < '0' + G8_MAX_HANDLES && !what[2] && is_field(o))
        *got = (int)(fld(o)->hnd[what[1] - '0'] * 1000.0f + 0.5f);
    else if (what[0] == 'u' && what[1] >= '0' && what[1] < '0' + G8_MAX_PARAMS && !what[2] && snd(o))
        *got = (int)(snd(o)->u[what[1] - '0'] * 1000.0f + 0.5f);
    else
        return 0;
    return 1;
}
#endif
