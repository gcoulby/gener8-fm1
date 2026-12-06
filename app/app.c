/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* GENER8-FM1, M1: one page frame, the four knobs on two pages of parameters,
 * an FM sound played from the keys, and the render's own load (average and
 * peak) on the screen. Part of fm1-base's unity build (device/unity.c,
 * host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * The engine is in core/, compiled apart. */
#include "fm.h"
#include "g8math.h"

/* ------------------------------------------------------------- colours --- */
/* Gener8's: the background, the ink, and one colour per role (src/ui/theme.ts) */
#define C_BG RGB(11, 11, 14)
#define C_INK RGB(233, 228, 218)
#define C_INK_DIM RGB(110, 107, 102)
#define C_FAINT RGB(32, 32, 37)
#define C_SOUND RGB(243, 233, 216)
#define C_GEN RGB(240, 168, 48)

/* ---------------------------------------------------------- parameters --- */
/* each knob turns a position u in 0..1; the value follows the parameter's curve */
typedef struct {
    const char *label;
    float min, max;
    float log2_ratio;                    /* log2(max / min) for an exponential curve, 0 for linear */
    float u_default;                     /* u of Gener8's default value */
    uint8_t unit;                        /* how the value is written */
} param_spec;

enum { U_PLAIN, U_TIME, U_PCT };

static const param_spec SPEC[G8_FM_NPARAMS] = {
    [G8_FM_RATIO] = {"RATIO", 0.5f, 8.0f, 0.0f, 0.4f, U_PLAIN},
    [G8_FM_INDEX] = {"INDEX", 0.0f, 10.0f, 0.0f, 0.3f, U_PLAIN},
    [G8_FM_IDECAY] = {"I.DECAY", 0.02f, 6.0f, 8.228819f, 0.596303f, U_TIME},
    [G8_FM_IFLOOR] = {"I.FLOOR", 0.0f, 1.0f, 0.0f, 0.05f, U_PCT},
    [G8_FM_ATTACK] = {"ATTACK", 0.001f, 4.0f, 11.965784f, 0.083572f, U_TIME},
    [G8_FM_DECAY] = {"DECAY", 0.01f, 8.0f, 9.643856f, 0.825998f, U_TIME},
    [G8_FM_SUSTAIN] = {"SUSTAIN", 0.0f, 1.0f, 0.0f, 0.0f, U_PCT},
    [G8_FM_RELEASE] = {"RELEASE", 0.01f, 10.0f, 9.965784f, 0.825701f, U_TIME},
};

static float param_value(int i, float u)
{
    const param_spec *s = &SPEC[i];
    if (s->log2_ratio > 0.0f)
        return s->min * g8_exp2(u * s->log2_ratio);
    return s->min + (s->max - s->min) * u;
}

/* knob pages: the page buttons choose which four parameters K1..K4 turn */
typedef struct {
    const char *name;
    uint8_t button;                      /* plat.h B_* */
    uint8_t param[4];
} knob_page;

static const knob_page PAGES[] = {
    {"OPERATORS", B_HOME, {G8_FM_RATIO, G8_FM_INDEX, G8_FM_IDECAY, G8_FM_IFLOOR}},
    {"AMP", B_ENV, {G8_FM_ATTACK, G8_FM_DECAY, G8_FM_SUSTAIN, G8_FM_RELEASE}},
};
#define NPAGES (sizeof PAGES / sizeof PAGES[0])

/* ------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x47384D31u            /* "G8M1": another magic loads defaults */
typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t page;                        /* knob page shown */
    uint8_t rsv[2];
    float u[G8_FM_NPARAMS];
} settings_t;
static settings_t set;
static uint8_t set_dirty;

/* --------------------------------------------------------------- engine --- */
static g8_fm synth;                      /* the audio interrupt's alone */
static g8_fm_params prm;                 /* written by the main loop, read by the render */

/* note events from the main loop to the render: one writer, one reader */
#define EVQ 32u
static volatile uint32_t evq[EVQ];
static volatile uint32_t evq_head, evq_tail;

static void ev_push(int32_t note, uint32_t vel, int on)
{
    uint32_t h = evq_head;
    if (h - evq_tail >= EVQ)
        return;                          /* full: the render is far behind; drop it */
    evq[h % EVQ] = (uint32_t)note | vel << 8 | (uint32_t)(on != 0) << 16;
    evq_head = h + 1u;
}

static volatile uint32_t notes_played;   /* note-ons the render has started: the screen pulses on each */
static volatile int32_t last_note = -1;

static void play(uint32_t e)
{
    int32_t note = (int32_t)(e & 0x7Fu);
    uint32_t vel = (e >> 8) & 0x7Fu;
    if (e >> 16 & 1u) {
        g8_fm_note_on(&synth, note, (float)vel / 127.0f);
        last_note = note;
        notes_played++;
    } else {
        g8_fm_note_off(&synth, note);
    }
}

static void midi_in(void)                /* audio interrupt: what came in over USB and TRS */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st == 0x90u && d2)
            play(d1 | d2 << 8 | 1u << 16);
        else if (st == 0x80u || st == 0x90u)
            play(d1);
    }
}

/* the render's own cost, on plat_ticks24's clock: average and peak in tenths of a percent of a block's time */
static volatile uint32_t load_avg_q8;    /* average, x256 */
static volatile uint32_t load_peak;      /* the highest since the screen last took it */
static volatile uint32_t load_peak_all;  /* the highest since boot */
static volatile int32_t voices_now;

static float out_mono[APP_BLOCK];
static float gain_now;                   /* glides to MASTER: no step at a block's edge */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t0 = plat_ticks24(), i, cost, budget;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    while (evq_tail != evq_head) {
        play(evq[evq_tail % EVQ]);
        evq_tail = evq_tail + 1u;
    }
    midi_in();
    for (i = 0; i < n; i++)
        out_mono[i] = 0.0f;
    g8_fm_render(&synth, &prm, out_mono, n);
    for (i = 0; i < n; i++) {
        float s;
        gain_now += (gain - gain_now) * 0.004f;
        s = g8_clampf(out_mono[i] * 0.5f, -1.0f, 1.0f) * gain_now;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
    voices_now = g8_fm_active(&synth);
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
    g8_fm_silence(&synth);
}

static void params_apply(void)
{
    int i;
    for (i = 0; i < G8_FM_NPARAMS; i++)
        prm.v[i] = param_value(i, set.u[i]);
}

static void settings_defaults(void)
{
    int i;
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.page = 0;
    for (i = 0; i < G8_FM_NPARAMS; i++)
        set.u[i] = SPEC[i].u_default;
}

static void settings_load(void)
{
    int i, ok = plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC &&
                set.octave >= -2 && set.octave <= 2 && set.page < NPAGES;
    for (i = 0; ok && i < G8_FM_NPARAMS; i++)
        ok = set.u[i] >= 0.0f && set.u[i] <= 1.0f;
    if (!ok)
        settings_defaults();
    params_apply();
}

void app_init(void)
{
    g8_math_init();
    g8_fm_init(&synth, APP_SR);
    settings_load();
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

static void value_text(int i, char *b)
{
    float v = prm.v[i];
    b[0] = 0;
    switch (SPEC[i].unit) {
    case U_TIME:
        if (v < 1.0f) {
            uint_text((uint32_t)(v * 1000.0f + 0.5f), b);
            text_cat(b, "ms");
        } else {
            fixed_text(v, 2, b);
            text_cat(b, "s");
        }
        break;
    case U_PCT:
        uint_text((uint32_t)(v * 100.0f + 0.5f), b);
        text_cat(b, "%");
        break;
    default:
        fixed_text(v, 2, b);
    }
}

/* tenths of a percent as "12.3" */
static void load_text(uint32_t tenths, char *b)
{
    char t[4] = {'.', (char)('0' + tenths % 10u), 0, 0};
    uint_text(tenths / 10u, b);
    text_cat(b, t);
}

/* -------------------------------------------------------------------- UI --- */
#define MAX_RINGS 4
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t notes_seen;
    float pulse;                         /* the sound's swell after a note, 1 falling to 0 */
    int16_t ring[MAX_RINGS];             /* a ring's radius as it spreads from the sound; 0 = none */
    uint32_t peak_shown, peak_until;     /* the peak held a second on the screen */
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

static void say_param(int i)
{
    char v[16];
    value_text(i, v);
    app_say(SPEC[i].label, v);
}

static void octave_step(int32_t d)
{
    int32_t o = set.octave + d;
    char t[4];
    if (o < -2 || o > 2)
        return;
    set.octave = (int8_t)o;
    set_dirty = 1;
    t[0] = o < 0 ? '-' : '+';
    t[1] = (char)('0' + (o < 0 ? -o : o));
    t[2] = 0;
    app_say("OCTAVE", t);
}

static void page_select(uint32_t p)
{
    set.page = (uint8_t)p;
    set_dirty = 1;
    ui.redraw_cards = 1;
    app_say("PAGE", PAGES[p].name);
}

static const char *const BTN_NAME[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                         "PLAY", "REC", "OCT-", "OCT+"};

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, p;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {            /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            ev_push(note, v ? v : 1u, 1);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ev_push(note, 0, 0);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        for (p = 0; p < NPAGES; p++)
            if (PAGES[p].button == k)
                break;
        if (p < NPAGES)
            page_select(p);
        else if (k == B_OCTDN)
            octave_step(-1);
        else if (k == B_OCTUP)
            octave_step(1);
        else if (k == B_SAVE) {
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
        } else {
            app_say(BTN_NAME[k], "EMPTY");
        }
    }
    for (k = 0; k < 4u; k++) {               /* K1..K4: the shown page's four parameters */
        int32_t e = plat_enc((int)(EN_K1 + k));
        int i = PAGES[set.page].param[k];
        if (!e)
            continue;
        set.u[i] = g8_clampf(set.u[i] + 0.01f * (float)e, 0.0f, 1.0f);
        prm.v[i] = param_value(i, set.u[i]);
        set_dirty = 1;
        ui.redraw_cards = 1;
        say_param(i);
    }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | 1u << PAGES[set.page].button | (set_dirty ? 1u << B_SAVE : 0u), keys);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------- drawing --- */
static int32_t isqrt(int32_t v)
{
    int32_t r = 0;
    while ((r + 1) * (r + 1) <= v)
        r++;
    return r;
}

static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t w = isqrt(r * r - dy * dy);
        cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

static void ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x = r, y = 0, err = 1 - r;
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

static uint16_t mix(uint16_t a, uint16_t b, uint32_t t256)   /* a to b, t in 0..256 */
{
    uint32_t ra = a >> 11, ga = (a >> 5) & 63u, ba = a & 31u, rb = b >> 11, gb = (b >> 5) & 63u, bb = b & 31u;
    return (uint16_t)(((ra + ((rb - ra) * t256 >> 8)) & 31u) << 11 | ((ga + ((gb - ga) * t256 >> 8)) & 63u) << 5 |
                      ((ba + ((bb - ba) * t256 >> 8)) & 31u));
}

#define HEAD_H 24
#define PAGE_Y 26
#define PAGE_H 144
#define CARDS_Y 172
#define CARDS_H 68

static void draw_head(void)
{
    char t[16], u[16];
    uint32_t now = plat_ms();
    int32_t x;
    cv_begin(240, HEAD_H, C_BG);
    if (now < ui.msg_until) {
        x = cv_text(6, 4, &FONT_B, ui.msg[0], C_INK);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_GEN);
    } else {
        x = cv_text(6, 4, &FONT_B, APP_NAME, C_INK);
        cv_text(x + 8, 7, &FONT_XS, PAGES[set.page].name, C_INK_DIM);
        load_text(load_avg_q8 >> 8, t);
        load_text(ui.peak_shown, u);
        text_cat(t, " / ");
        text_cat(t, u);
        text_cat(t, "%");
        cv_text(234 - text_w(&FONT_XS, t), 7, &FONT_XS, t, ui.peak_shown > 900u ? C_GEN : C_INK_DIM);
    }
    cv_blit(0, 0);
}

static void draw_page(void)
{
    int32_t gx, gy, cx = 120, cy = PAGE_H / 2, i;
    char t[16];
    cv_begin(240, PAGE_H, C_BG);
    for (gy = 12; gy < PAGE_H; gy += 24)     /* the page's grid, faint */
        for (gx = 12; gx < 240; gx += 24)
            cv_pset(gx, gy, C_FAINT);
    cv_rect(4, 0, 232, 1, C_FAINT);          /* the page's bounds */
    cv_rect(4, PAGE_H - 1, 232, 1, C_FAINT);
    cv_rect(4, 0, 1, PAGE_H, C_FAINT);
    cv_rect(235, 0, 1, PAGE_H, C_FAINT);
    for (i = 0; i < MAX_RINGS; i++)          /* rings spreading from the sound, fading as they go */
        if (ui.ring[i])
            ring(cx, cy, ui.ring[i], mix(C_SOUND, C_BG, (uint32_t)ui.ring[i] * 256u / 90u));
    disc(cx, cy, 9 + (int32_t)(ui.pulse * 7.0f), mix(C_BG, C_SOUND, 150u + (uint32_t)(ui.pulse * 106.0f)));
    uint_text((uint32_t)voices_now, t);
    text_cat(t, "/8");
    cv_text(10, PAGE_H - 16, &FONT_XS, "FM", C_SOUND);
    cv_text(30, PAGE_H - 16, &FONT_XS, t, C_INK_DIM);
    cv_blit(0, PAGE_Y);
}

static void draw_cards(void)
{
    int32_t k;
    char v[16];
    cv_begin(240, CARDS_H, C_BG);
    for (k = 0; k < 4; k++) {
        int i = PAGES[set.page].param[k];
        int32_t x = 4 + k * 59, w = 55;
        cv_rect(x, 0, w, 1, C_FAINT);
        cv_text(x + 2, 6, &FONT_XS, SPEC[i].label, C_INK_DIM);
        value_text(i, v);
        cv_text(x + 2, 24, &FONT_S, v, C_SOUND);
        cv_rect(x + 2, 46, w - 4, 3, C_FAINT);
        cv_rect(x + 2, 46, (int32_t)(set.u[i] * (float)(w - 4) + 0.5f), 3, C_SOUND);
        v[0] = 'K';
        v[1] = (char)('1' + k);
        v[2] = 0;
        cv_text(x + 2, 52, &FONT_XS, v, C_INK_DIM);
    }
    cv_blit(0, CARDS_Y);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BG);
    ui.redraw_head = ui.redraw_page = ui.redraw_cards = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms(), n = notes_played, pk = load_peak, i;
    int animating = 0;
    input();
    ann_tick(now);
    load_peak = 0;
    if (pk >= ui.peak_shown || now >= ui.peak_until) {   /* the peak, held a second */
        ui.peak_shown = pk;
        ui.peak_until = now + 1000u;
    }
    if (n != ui.notes_seen) {                /* a note: the sound swells and sends a ring out */
        ui.notes_seen = n;
        ui.pulse = 1.0f;
        for (i = 0; i < MAX_RINGS && ui.ring[i]; i++)
            ;
        if (i < MAX_RINGS)
            ui.ring[i] = 12;
    }
    if (ui.pulse > 0.0f) {
        ui.pulse = ui.pulse > 0.06f ? ui.pulse * 0.88f : 0.0f;
        animating = 1;
    }
    for (i = 0; i < MAX_RINGS; i++)
        if (ui.ring[i]) {
            ui.ring[i] = ui.ring[i] < 90 ? (int16_t)(ui.ring[i] + 3) : 0;
            animating = 1;
        }
    {
        static int32_t voices_drawn = -1;
        if (voices_now != voices_drawn) {
            voices_drawn = voices_now;
            animating = 1;
        }
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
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
        draw_page();
    }
    if (ui.redraw_cards) {
        ui.redraw_cards = 0;
        draw_cards();
    }
}

#ifdef PLAT_HOST
/* expect WHAT VALUE: note, voices, page, octave, dirty, notes, load_peak (tenths of %), uN (u of parameter N x1000) */
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "note"))
        *got = last_note;
    else if (!strcmp(what, "voices"))
        *got = voices_now;
    else if (!strcmp(what, "page"))
        *got = set.page;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "notes"))
        *got = (int)notes_played;
    else if (!strcmp(what, "load_peak"))
        *got = (int)load_peak_all;
    else if (what[0] == 'u' && what[1] >= '0' && what[1] < '0' + G8_FM_NPARAMS && !what[2])
        *got = (int)(set.u[what[1] - '0'] * 1000.0f + 0.5f);
    else
        return 0;
    return 1;
}
#endif
