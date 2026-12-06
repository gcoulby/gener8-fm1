/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The page engine. Its block follows Gener8's src/core/engine.ts (MIT,
 * Copyright (c) 2026 Graham Coulby), reduced to what a page holds. */
#include "page.h"
#include "g8math.h"
#include "music.h"

#define MASTER_GAIN 0.9f

/* ------------------------------------------------------------- the patch --- */

static void field_put(g8_field *f, int type, uint8_t id, float x, float y)
{
    const g8_field_type *t = g8_field_types[type];
    int i;
    f->type = (int8_t)type;
    f->id = id;
    f->x = x;
    f->y = y;
    f->w = t->w;
    f->h = t->h;
    for (i = 0; i < G8_MAX_HANDLES; i++)
        f->hnd[i] = i < t->nhandles ? t->handle[i].def : 0.0f;
    for (i = 0; i < 2; i++) {
        f->axis_to[i] = t->axis_to[i];
        f->axis_min[i] = t->axis_min[i];
        f->axis_max[i] = t->axis_max[i];
    }
}

static void sound_put(g8_sound *s, int type, uint8_t id, float x, float y, const float *u)
{
    const g8_sound_type *t = g8_sound_types[type];
    int i;
    s->type = (int8_t)type;
    s->id = id;
    s->x = x;
    s->y = y;
    s->size = 40.0f;
    s->reach = G8_RIPPLE_REACH;
    for (i = 0; i < G8_MAX_PARAMS; i++)
        s->u[i] = i < t->nparams ? t->params[i].u_default : 0.0f;
    for (i = 0; u && i < t->nparams; i++)
        if (u[i] >= 0.0f)
            s->u[i] = u[i];
}

void g8_patch_default(g8_patch *p)
{
    /* each sound's own voice: the knob positions that differ from the type's defaults (-1 keeps it) */
    static const float VOICE[G8_PAGE_SOUNDS][8] = {
        {-1, -1, -1, -1, -1, -1, -1, -1},                     /* bell: ratio 3.5, index 3 */
        {0.0667f, 0.15f, -1, -1, -1, -1, -1, 0.70f},          /* soft key: ratio 1, index 1.5 */
        {0.8667f, 0.2f, -1, -1, -1, 0.716f, -1, 0.767f},      /* glass: ratio 7 */
        {0.2f, 0.4f, -1, -1, -1, -1, -1, -1},                 /* ratio 2, index 4 */
        {0.0f, 0.25f, -1, 0.3f, -1, -1, -1, -1},              /* low: ratio 0.5 */
        {0.6f, 0.1f, -1, -1, 0.3f, -1, -1, -1},               /* ratio 5, slow attack */
    };
    static const float POS[G8_PAGE_SOUNDS][2] = {
        {-240.0f, 120.0f}, {-120.0f, -10.0f}, {-10.0f, -100.0f}, {110.0f, -40.0f}, {0.0f, 70.0f}, {-80.0f, 200.0f},
    };
    int fm = 0, i;
    p->seed = 2024u;
    p->tempo = 90.0f;
    p->root = 2;     /* D */
    p->scale = 6;    /* major pentatonic */
    for (i = 0; i < G8_PAGE_FIELDS; i++)
        p->field[i].type = -1;
    field_put(&p->field[0], g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    field_put(&p->field[1], g8_field_type_find("PULSE"), 2, -170.0f, 50.0f);
    field_put(&p->field[2], g8_field_type_find("PROB"), 3, -90.0f, -40.0f);
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        sound_put(&p->sound[i], fm, (uint8_t)(101 + i), POS[i][0], POS[i][1], VOICE[i]);
}

void g8_patch_preset(g8_patch *p, int which)
{
    static const float LOW[4][8] = {
        {0.0667f, 0.12f, -1, 0.2f, -1, -1, -1, 0.8f},   /* soft: ratio 1 */
        {0.0f, 0.25f, -1, 0.3f, -1, -1, -1, -1},        /* ratio 0.5 */
        {0.2f, 0.2f, -1, -1, -1, -1, -1, -1},           /* ratio 2 */
        {0.0667f, 0.3f, -1, -1, 0.25f, -1, -1, -1},     /* ratio 1, slow attack */
    };
    static const float LOW_POS[4][2] = {{-60.0f, -90.0f}, {70.0f, -60.0f}, {20.0f, 60.0f}, {200.0f, -120.0f}};
    static const float BELL[5][8] = {
        {-1, 0.35f, -1, -1, -1, -1, -1, -1},            /* ratio 3.5 */
        {0.8667f, 0.2f, -1, -1, -1, 0.9f, -1, 0.85f},   /* ratio 7, long */
        {0.6f, 0.15f, -1, -1, -1, -1, -1, -1},          /* ratio 5 */
        {-1, 0.25f, -1, -1, -1, -1, -1, 0.85f},         /* ratio 3.5, long */
        {0.2f, 0.3f, -1, -1, -1, -1, -1, -1},           /* ratio 2 */
    };
    static const float BELL_POS[5][2] = {{10.0f, 100.0f}, {130.0f, 20.0f}, {60.0f, -40.0f}, {-90.0f, 120.0f}, {-70.0f, -80.0f}};
    int i, fm = 0;
    g8_patch_default(p);
    if (which == 0)
        return;
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        p->sound[i].type = -1;
    p->field[2].type = -1;
    if (which == 1 || which == 3) {
        p->field[0].axis_min[1] = 36.0f;   /* a lower pitch range */
        p->field[0].axis_max[1] = 72.0f;
        p->field[1].x = 0.0f;
        p->field[1].y = -20.0f;
        p->field[1].w = p->field[1].h = 300.0f;
        p->field[1].hnd[0] = 0.375f;       /* 3 of 8 */
        p->field[1].hnd[1] = 6.0f / 14.0f;
        for (i = 0; i < 4; i++)
            sound_put(&p->sound[i], fm, (uint8_t)(101 + i), LOW_POS[i][0] * (which == 3 ? -1.0f : 1.0f), LOW_POS[i][1],
                      LOW[i]);
    } else {
        p->field[0].axis_min[1] = 60.0f;   /* a higher one */
        p->field[0].axis_max[1] = 96.0f;
        p->field[1].x = 60.0f;
        p->field[1].y = 40.0f;
        p->field[1].w = p->field[1].h = 260.0f;
        p->field[1].hnd[0] = 0.19f;        /* 3 of 16 */
        p->field[2].type = (int8_t)g8_field_type_find("PROB");
        p->field[2].x = 100.0f;
        p->field[2].y = 80.0f;
        p->field[2].w = p->field[2].h = 160.0f;
        p->field[2].hnd[0] = 0.5f;
        for (i = 0; i < 5; i++)
            sound_put(&p->sound[i], fm, (uint8_t)(101 + i), BELL_POS[i][0], BELL_POS[i][1], BELL[i]);
    }
}

/* -------------------------------------------------------------- geometry --- */

float g8_field_depth(const g8_field *f, int shape, float px, float py)
{
    float dx = px - f->x, dy = py - f->y;
    if (shape == G8_SHAPE_CIRCLE) {
        float r = f->w * 0.5f;
        return r > 0.0f ? 1.0f - g8_sqrt(dx * dx + dy * dy) / r : 0.0f;
    } else {
        float hw = f->w * 0.5f, hh = f->h * 0.5f;
        float ex = hw - (dx < 0.0f ? -dx : dx), ey = hh - (dy < 0.0f ? -dy : dy);
        float inr = hw < hh ? hw : hh;
        return inr > 0.0f ? (ex < ey ? ex : ey) / inr : 0.0f;
    }
}

/* ----------------------------------------------------------------- setup --- */

void g8_page_init(g8_page *pg, g8_patch *p, float sr, int voices)
{
    g8_pool_init(&pg->own_pool, voices);
    g8_page_init_shared(pg, p, sr, &pg->own_pool, 0);
}

void g8_page_init_shared(g8_page *pg, g8_patch *p, float sr, g8_pool *pool, int base)
{
    int i;
    pg->patch = p;
    pg->pool = pool;
    pg->base = (int8_t)base;
    pg->listen = 0;
    pg->steps = 0;
    pg->nkick = 0;
    pg->out = 0;
    pg->kick_vel = 1.0f;
    pg->kick_chain = 0;
    pg->sr = sr;
    pg->sample = 0;
    pg->tick = 0;
    pg->tfrac = 0.0f;
    pg->running = 1;
    pg->nev = 0;
    pg->on_note = 0;
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound_rt *s = &pg->srt[i];
        s->gl = s->gr = 0.0f;
        s->answered = 0;
        s->last_ripple = 0;
        pg->notes[i] = 0;
        pg->last_vel[i] = 0.0f;
    }
}

void g8_page_silence(g8_page *pg)
{
    int i;
    g8_pool_silence(pg->pool);
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    pg->nev = 0;
    pg->nkick = 0;
}

void g8_page_idle(g8_page *pg, uint32_t n)
{
    float tps = g8_clampf(pg->patch->tempo, 20.0f, 300.0f) * (float)G8_PPQ / (60.0f * pg->sr), whole;
    int i;
    for (i = 0; i < pg->pool->cap; i++) {
        g8_voice *v = &pg->pool->v[i];
        int o = v->owner - pg->base;
        if (v->stage && o >= 0 && o < G8_PAGE_SOUNDS)
            v->stage = 0;
    }
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    pg->nev = 0;
    pg->nkick = 0;
    pg->out = 0;
    pg->sample += n;
    pg->tfrac += (float)n * tps;
    whole = (float)g8_floor_i(pg->tfrac);
    pg->tick += (uint32_t)whole;
    pg->tfrac -= whole;
}

int g8_page_voices(const g8_page *pg) { return g8_pool_active(pg->pool); }

void g8_page_kick(g8_page *pg, uint32_t at, float vel, int chain)
{
    g8_kick *k;
    if (pg->nkick >= G8_KICKS)
        return;
    k = &pg->kick[pg->nkick++];
    k->at = at;
    k->vel = vel;
    k->chain = (uint8_t)chain;
}

static float ripple_speed(const g8_page *pg)   /* world units a sample */
{
    return G8_RIPPLE_SPEED * pg->patch->tempo / (60.0f * pg->sr);
}

float g8_page_ripple_radius(const g8_page *pg, uint32_t samples) { return (float)samples * ripple_speed(pg); }

/* ---------------------------------------------------------------- events --- */

static g8_event *event_new(g8_page *pg)
{
    return pg->nev < G8_EVENTS ? &pg->ev[pg->nev++] : 0;
}

void g8_page_key_on(g8_page *pg, int sound, float note, float vel)
{
    g8_event *e;
    if (sound < 0 || sound >= G8_PAGE_SOUNDS || pg->patch->sound[sound].type < 0 || !(e = event_new(pg)))
        return;
    e->tick = pg->tick;
    e->tfrac = pg->tfrac;
    e->dur = 0;
    e->pitch = note;
    e->vel = vel;
    e->sound = (int8_t)sound;
    e->chain = 0;
    e->held = 1;
}

void g8_page_key_off(g8_page *pg, int sound, float note)
{
    int t;
    if (sound < 0 || sound >= G8_PAGE_SOUNDS || (t = pg->patch->sound[sound].type) < 0)
        return;
    g8_pool_off(pg->pool, g8_sound_types[t], pg->base + sound, note);
}

void g8_emit(const g8_field_ctx *c, int sound, uint32_t tick, int32_t degree, float vel, uint32_t dur_ticks)
{
    g8_page *pg = c->page;
    const g8_scale *sc = &g8_scales[pg->patch->scale];
    g8_event *e = event_new(pg);
    float d;
    if (!e)
        return;
    e->tick = tick;
    e->tfrac = 0.0f;
    d = (float)dur_ticks / pg->tps;
    e->dur = d < 1.0f ? 1u : (uint32_t)d;
    e->pitch = (float)g8_index_midi(pg->srt[sound].root_index + degree, pg->patch->root, sc);
    e->vel = vel * pg->kick_vel;
    e->sound = (int8_t)sound;
    e->chain = pg->kick_chain;
    e->held = 0;
}

/* sample offset in this block of a moment in ticks */
static uint32_t tick_offset(const g8_page *pg, uint32_t tick, float tfrac, uint32_t n)
{
    float t = (float)(int32_t)(tick - pg->t0) + (tfrac - pg->f0);
    int32_t off = g8_floor_i(t / pg->tps);
    return off < 0 ? 0u : off >= (int32_t)n ? n - 1u : (uint32_t)off;
}

/* -------------------------------------------------------------- the block --- */

static void place(g8_page *pg)
{
    g8_patch *p = pg->patch;
    const g8_scale *sc = &g8_scales[p->scale];
    int i, j, k;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound *s = &p->sound[i];
        g8_sound_rt *rt = &pg->srt[i];
        const g8_sound_type *t;
        float value[G8_MAX_PARAMS], level = 0.0f;
        if (s->type < 0)
            continue;
        t = g8_sound_types[s->type];
        rt->pitch = (float)G8_Y0_MIDI;
        rt->pan = 0.0f;
        rt->reach = g8_clampf(s->reach, 0.0f, 24.0f);
        for (j = 0; j < G8_PAGE_FIELDS; j++) {   /* maps, lowest layer first: a higher one overrides */
            const g8_field *f = &p->field[j];
            float half[2], off[2];
            if (f->type < 0 || g8_field_types[f->type]->role != G8_ROLE_MAP)
                continue;
            if (g8_field_depth(f, g8_field_types[f->type]->shape, s->x, s->y) < 0.0f)
                continue;
            off[0] = s->x - f->x;
            off[1] = s->y - f->y;
            half[0] = f->w * 0.5f;
            half[1] = f->h * 0.5f;
            for (k = 0; k < 2; k++) {
                float lo = f->axis_min[k], hi = f->axis_max[k];
                float v = half[k] > 0.0f ? (lo + hi) * 0.5f + off[k] * (hi - lo) * 0.5f / half[k] : (lo + hi) * 0.5f;
                switch (f->axis_to[k]) {
                case G8_TO_PITCH:
                    rt->pitch = g8_clampf(v, G8_MIDI_MIN, G8_MIDI_MAX);
                    break;
                case G8_TO_PAN:
                    rt->pan = g8_clampf(v, -1.0f, 1.0f);
                    break;
                case G8_TO_LEVEL:
                    level = g8_clampf(v, -40.0f, 12.0f);
                    break;
                case G8_TO_REACH:
                    rt->reach = g8_clampf(v, 0.0f, 24.0f);
                    break;
                }
            }
        }
        rt->root_index = g8_nearest_index(rt->pitch, p->root, sc);
        rt->gain = s->size / G8_UNITY_SIZE * (level != 0.0f ? g8_db_gain(level) : 1.0f);
        for (j = 0; j < t->nparams; j++)
            value[j] = g8_param_value(&t->params[j], g8_clampf(s->u[j], 0.0f, 1.0f));
        t->coefs(value, pg->sr, rt->coef);
    }
}

/* membership, and the generators */
static void generate(g8_page *pg)
{
    g8_patch *p = pg->patch;
    g8_member m[G8_PAGE_SOUNDS];
    int i, j;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        pg->srt[i].driven = 0;
        pg->srt[i].ntrans = 0;
    }

    for (j = 0; j < G8_PAGE_FIELDS; j++) {
        const g8_field *f = &p->field[j];
        const g8_field_type *t;
        int nm = 0;
        if (f->type < 0)
            continue;
        t = g8_field_types[f->type];
        if (t->role != G8_ROLE_GENERATOR && t->role != G8_ROLE_TRANSFORMER)
            continue;
        for (i = 0; i < G8_PAGE_SOUNDS; i++) {
            const g8_sound *s = &p->sound[i];
            g8_sound_rt *rt = &pg->srt[i];
            float depth;
            if (s->type < 0 || (depth = g8_field_depth(f, t->shape, s->x, s->y)) <= 0.0f)
                continue;
            if (t->role == G8_ROLE_GENERATOR) {
                float a = g8_atan2_turns(s->x - f->x, s->y - f->y);   /* clockwise from up */
                rt->driven = 1;
                m[nm].sound = (int8_t)i;
                m[nm].depth = depth;
                m[nm].angle = a < 0.0f ? a + 1.0f : a;
                nm++;
            } else {
                rt->trans[rt->ntrans] = (int8_t)j;
                rt->tdepth[rt->ntrans] = depth;
                rt->ntrans++;
            }
        }
        if (t->role == G8_ROLE_GENERATOR && nm) {
            g8_field_ctx c;
            int k;
            c.page = pg;
            c.seed = p->seed;
            c.id = f->id;
            c.h = f->hnd;
            c.t0 = pg->t0;
            c.f0 = pg->f0;
            c.len = pg->len;
            if (!pg->listen) {
                if (pg->running)
                    t->schedule(&c, m, nm);
            } else if (t->step) {
                for (k = 0; k < pg->nkick; k++) {   /* each kick turns it one step, at the kick's moment */
                    int32_t off = (int32_t)(pg->kick[k].at - pg->s0);
                    float tt = pg->f0 + (float)(off < 0 ? 0 : off) * pg->tps;
                    pg->kick_vel = pg->kick[k].vel;
                    pg->kick_chain = pg->kick[k].chain;
                    t->step(&c, m, nm, pg->steps + (uint32_t)k, pg->t0 + (uint32_t)g8_floor_i(tt));
                }
                pg->kick_vel = 1.0f;
                pg->kick_chain = 0;
            }
        }
    }
}

static void ripple_arrivals(g8_page *pg, uint32_t n)
{
    g8_patch *p = pg->patch;
    const g8_scale *sc = &g8_scales[p->scale];
    float sps = ripple_speed(pg);
    float refr = G8_REFRACTORY_BEATS * 60.0f / p->tempo * pg->sr;
    float ripple_dur = (float)(G8_PPQ / 8u) / pg->tps;
    int i, j;
    for (i = 0; i < G8_RIPPLES; i++) {
        g8_ripple *r = &pg->rip[i];
        if (!g8_ripple_travels(r, pg->s0, sps))
            continue;
        for (j = 0; j < G8_PAGE_SOUNDS; j++) {
            const g8_sound *s = &p->sound[j];
            g8_sound_rt *rt = &pg->srt[j];
            float d, vel;
            uint32_t at;
            int32_t off;
            g8_event *e;
            if (s->type < 0 || rt->driven || !g8_ripple_reaches(r, j, s->x, s->y, pg->s0, n, sps, &at, &d))
                continue;
            off = (int32_t)(at - pg->s0);
            if (rt->answered && (float)(int32_t)(at - rt->last_ripple) < refr)
                continue;
            vel = g8_ripple_vel(r, d);
            if (vel < 0.05f || !(e = event_new(pg)))
                continue;
            rt->answered = 1;
            rt->last_ripple = at;
            {
                float t = pg->f0 + (float)off * pg->tps;
                int32_t whole = g8_floor_i(t);
                e->tick = pg->t0 + (uint32_t)whole;
                e->tfrac = t - (float)whole;
            }
            e->dur = ripple_dur < 1.0f ? 1u : (uint32_t)ripple_dur;
            e->pitch = (float)g8_index_midi(rt->root_index, p->root, sc);
            e->vel = vel;
            e->sound = (int8_t)j;
            e->chain = (uint8_t)(r->chain + 1u);
            e->held = 0;
        }
    }
}

/* transformers drop or change each new note, then the notes are put in time order */
static void transform_and_sort(g8_page *pg, uint32_t n)
{
    g8_patch *p = pg->patch;
    int i, j, kept = 0;
    for (i = 0; i < pg->nev; i++) {
        g8_event e = pg->ev[i];
        g8_sound_rt *rt = &pg->srt[e.sound];
        int keep = 1;
        for (j = 0; j < rt->ntrans && keep && !e.held; j++) {
            const g8_field *f = &p->field[rt->trans[j]];
            g8_field_ctx c;
            if (f->type < 0)
                continue;
            c.page = pg;
            c.seed = p->seed;
            c.id = f->id;
            c.h = f->hnd;
            c.t0 = pg->t0;
            c.f0 = pg->f0;
            c.len = pg->len;
            keep = g8_field_types[f->type]->transform(&c, &e, rt->tdepth[j]);
        }
        if (!keep)
            continue;
        pg->ev[kept] = e;
        pg->ev_off[kept] = (uint16_t)tick_offset(pg, e.tick, e.tfrac, n);
        kept++;
    }
    pg->nev = kept;
    for (i = 1; i < kept; i++) {   /* stable: notes at one moment keep the order they were made in */
        g8_event e = pg->ev[i];
        uint16_t o = pg->ev_off[i];
        for (j = i; j > 0 && pg->ev_off[j - 1] > o; j--) {
            pg->ev[j] = pg->ev[j - 1];
            pg->ev_off[j] = pg->ev_off[j - 1];
        }
        pg->ev[j] = e;
        pg->ev_off[j] = o;
    }
}

static void ripple_emit(g8_page *pg, int sound, uint32_t at, float vel, int chain)
{
    const g8_sound *s = &pg->patch->sound[sound];
    const g8_sound_rt *rt = &pg->srt[sound];
    if (chain >= G8_MAX_CHAIN || rt->reach <= 0.0f)
        return;
    g8_ripple_start(g8_ripple_slot(pg->rip, G8_RIPPLES), s->x, s->y, at, rt->reach * s->size, vel, sound, chain);
}

static void start(g8_page *pg, const g8_event *e, uint32_t pos)
{
    const g8_sound *s = &pg->patch->sound[e->sound];
    const g8_sound_type *t;
    g8_voice *v;
    uint32_t at = pg->s0 + pos;
    if (s->type < 0)
        return;
    t = g8_sound_types[s->type];
    v = g8_pool_pick(pg->pool);
    g8_pool_start(pg->pool, v, t, pg->srt[e->sound].coef, pg->sr, pg->base + e->sound, e->pitch, e->vel);
    if (!e->held) {
        v->timed = 1;
        v->off_at = at + (e->dur ? e->dur : 1u);
    }
    pg->notes[e->sound]++;
    pg->last_vel[e->sound] = e->vel;
    ripple_emit(pg, e->sound, at, e->vel, e->chain);
    if (!pg->out || e->vel > pg->out_vel) {
        pg->out = 1;
        pg->out_at = at;
        pg->out_vel = e->vel;
        pg->out_chain = e->chain;
    }
    if (pg->on_note)
        pg->on_note(pg->on_note_ctx, e->sound, at, e->pitch, e->vel, e->chain);
}

/* the voices from a to b, each panned by its sound, the gains ramped across the block */
static void voices(g8_page *pg, float *l, float *r, uint32_t a, uint32_t b, uint32_t n, const float *gl,
                   const float *gr)
{
    float inv = 1.0f / (float)n;
    int i;
    for (i = 0; i < pg->pool->cap; i++) {
        g8_voice *v = &pg->pool->v[i];
        const g8_sound *s;
        const g8_sound_rt *rt;
        float l0, r0, dl, dr;
        uint32_t k, len = b - a;
        int o = v->owner - pg->base;
        if (!v->stage || o < 0 || o >= G8_PAGE_SOUNDS)
            continue;
        s = &pg->patch->sound[o];
        if (s->type < 0) {
            v->stage = 0;
            continue;
        }
        rt = &pg->srt[o];
        for (k = 0; k < len; k++)
            pg->tmp[k] = 0.0f;
        g8_sound_types[s->type]->render(v, rt->coef, pg->tmp, len);
        dl = (gl[o] - rt->gl) * inv;
        dr = (gr[o] - rt->gr) * inv;
        l0 = rt->gl + dl * (float)(a + 1u);
        r0 = rt->gr + dr * (float)(a + 1u);
        for (k = 0; k < len; k++) {
            l[a + k] += pg->tmp[k] * l0;
            r[a + k] += pg->tmp[k] * r0;
            l0 += dl;
            r0 += dr;
        }
    }
}

void g8_page_render(g8_page *pg, float *l, float *r, uint32_t n)
{
    if (n > G8_BLOCK_MAX)
        n = G8_BLOCK_MAX;
    g8_page_mix(pg, l, r, n);
    g8_master_out(l, r, n);
}

void g8_master_out(float *l, float *r, uint32_t n)
{
    uint32_t k;
    for (k = 0; k < n; k++) {   /* master level, then a gentle soft clip above 0.6 */
        float a = l[k] * MASTER_GAIN, b = r[k] * MASTER_GAIN;
        if (a > 0.6f)
            a = 0.6f + 0.4f * g8_tanh((a - 0.6f) / 0.4f);
        else if (a < -0.6f)
            a = -0.6f - 0.4f * g8_tanh((-a - 0.6f) / 0.4f);
        if (b > 0.6f)
            b = 0.6f + 0.4f * g8_tanh((b - 0.6f) / 0.4f);
        else if (b < -0.6f)
            b = -0.6f - 0.4f * g8_tanh((-b - 0.6f) / 0.4f);
        l[k] = a;
        r[k] = b;
    }
}

void g8_page_mix(g8_page *pg, float *l, float *r, uint32_t n)
{
    g8_patch *p = pg->patch;
    float gl[G8_PAGE_SOUNDS], gr[G8_PAGE_SOUNDS], whole;
    uint32_t pos = 0, k;
    int i, ei = 0;
    if (n > G8_BLOCK_MAX)
        n = G8_BLOCK_MAX;
    if (p->scale >= (uint8_t)g8_nscales)
        p->scale = 0;
    if (p->root > 11)
        p->root = 0;
    p->tempo = g8_clampf(p->tempo, 20.0f, 300.0f);
    pg->s0 = pg->sample;
    pg->t0 = pg->tick;
    pg->f0 = pg->tfrac;
    pg->tps = p->tempo * (float)G8_PPQ / (60.0f * pg->sr);
    pg->len = (float)n * pg->tps;

    pg->out = 0;
    place(pg);
    generate(pg);
    pg->steps += pg->nkick;
    pg->nkick = 0;
    ripple_arrivals(pg, n);
    transform_and_sort(pg, n);

    for (i = 0; i < G8_PAGE_SOUNDS; i++) {   /* equal-power pan */
        float g = p->sound[i].type < 0 ? 0.0f : pg->srt[i].gain, a = (pg->srt[i].pan + 1.0f) * 0.125f;
        gl[i] = g * g8_sin_turns(a + 0.25f);
        gr[i] = g * g8_sin_turns(a);
    }
    for (k = 0; k < n; k++)
        l[k] = r[k] = 0.0f;
    while (pos < n) {
        uint32_t next = n;
        for (i = 0; i < pg->pool->cap; i++) {   /* gates that close now, before notes that start now */
            g8_voice *v = &pg->pool->v[i];
            int o = v->owner - pg->base;
            if (o < 0 || o >= G8_PAGE_SOUNDS)
                continue;
            if (v->stage && v->gate && v->timed && (int32_t)(v->off_at - (pg->s0 + pos)) <= 0) {
                v->gate = 0;
                g8_sound_types[p->sound[o].type < 0 ? 0 : p->sound[o].type]->note_off(v);
            }
        }
        while (ei < pg->nev && pg->ev_off[ei] <= pos)
            start(pg, &pg->ev[ei++], pos);
        if (ei < pg->nev)
            next = pg->ev_off[ei];
        for (i = 0; i < pg->pool->cap; i++) {
            const g8_voice *v = &pg->pool->v[i];
            int32_t d = (int32_t)(v->off_at - pg->s0);
            if (v->owner - pg->base < 0 || v->owner - pg->base >= G8_PAGE_SOUNDS)
                continue;
            if (v->stage && v->gate && v->timed && d > (int32_t)pos && d < (int32_t)next)
                next = (uint32_t)d;
        }
        voices(pg, l, r, pos, next, n, gl, gr);
        pos = next;
    }
    pg->nev = 0;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        pg->srt[i].gl = gl[i];
        pg->srt[i].gr = gr[i];
    }
    pg->sample += n;
    pg->tfrac += pg->len;
    whole = (float)g8_floor_i(pg->tfrac);
    pg->tick += (uint32_t)whole;
    pg->tfrac -= whole;
}
