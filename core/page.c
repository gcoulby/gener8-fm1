/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The page engine: one instrument's canvas. Its block follows Gener8's
 * src/core/engine.ts (MIT, Copyright (c) 2026 Graham Coulby), reduced to what
 * a page holds: motion, placement (maps), membership, generators, ripple
 * arrivals, the master's hits, transformers, the voices into each sound's own
 * buffer, then each sound through its inserts, gain and pan into the mix and
 * its sends to the buses. */
#include "page.h"
#include "fx.h"
#include "g8math.h"
#include "music.h"
#include "rand.h"

#define MASTER_GAIN 0.9f
#define SUS_FADE_IN 6.0f    /* seconds for a sustained sound to come in */
#define SUS_FADE_OUT 2.0f   /* and to go when its page stops */

/* ------------------------------------------------------------- the patch --- */

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

/* whose the page's waiting notes and fields' state are in the work */
static uint8_t owner_of(const g8_page *pg) { return (uint8_t)(pg->base + 1); }

void g8_patch_clear(g8_patch *p)
{
    int i;
    zero(p, sizeof *p);
    p->seed = 2024u;
    p->tempo = 64.0f;
    p->root = 2;
    for (i = 0; i < G8_PAGE_FIELDS; i++)
        p->field[i].type = -1;
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        p->sound[i].type = -1;
}

void g8_field_init(g8_field *f, int type, uint8_t id, float x, float y)
{
    const g8_field_type *t = g8_field_types[type];
    int k;
    zero(f, sizeof *f);
    f->type = (int8_t)type;
    f->id = id;
    f->x = x;
    f->y = y;
    f->w = t->w;
    f->h = t->h;
    for (k = 0; k < G8_MAX_HANDLES; k++)
        f->hnd[k] = k < t->nhandles ? t->handle[k].def : 0.0f;
    for (k = 0; k < 2; k++) {
        f->axis_to[k] = t->axis_to[k];
        f->axis_min[k] = t->axis_min[k];
        f->axis_max[k] = t->axis_max[k];
    }
    if (t->steps)   /* a sequencer has no axes: its steps take their place */
        for (k = 0; k < G8_STEPS; k++)
            g8_field_steps(f)[k] = t->steps[k];
    g8_motion_clear(&f->mot);
}

g8_field *g8_patch_field(g8_patch *p, int i, int type, uint8_t id, float x, float y)
{
    if (i < 0 || i >= G8_PAGE_FIELDS || type < 0 || type >= g8_nfield_types)
        return 0;
    g8_field_init(&p->field[i], type, id, x, y);
    return &p->field[i];
}

g8_sound *g8_patch_sound(g8_patch *p, int i, int type, uint8_t id, float x, float y, const float *u)
{
    g8_sound *s;
    const g8_sound_type *t;
    int k;
    if (i < 0 || i >= G8_PAGE_SOUNDS || type < 0 || type >= g8_nsound_types)
        return 0;
    s = &p->sound[i];
    t = g8_sound_types[type];
    zero(s, sizeof *s);
    s->type = (int8_t)type;
    s->id = id;
    s->x = x;
    s->y = y;
    s->size = 40.0f;
    s->reach = G8_RIPPLE_REACH;
    for (k = 0; k < G8_MAX_PARAMS; k++)
        s->u[k] = k < t->nparams ? t->params[k].u_default : 0.0f;
    for (k = 0; u && k < t->nparams; k++)
        if (u[k] >= 0.0f)
            s->u[k] = u[k];
    g8_motion_clear(&s->mot);
    return s;
}

void g8_sound_set(g8_sound *s, int param, float value)
{
    const g8_sound_type *t;
    if (!s || s->type < 0)
        return;
    t = g8_sound_types[s->type];
    if (param >= 0 && param < t->nparams)
        s->u[param] = g8_param_u(&t->params[param], value);
}

/* -------------------------------------------------------------- geometry --- */

float g8_pose_depth(const g8_pose *f, int shape, float px, float py)
{
    float dx = px - f->x, dy = py - f->y;
    if (shape == G8_SHAPE_CIRCLE) {
        float r = f->w * 0.5f;
        return r > 0.0f ? 1.0f - g8_sqrt(dx * dx + dy * dy) / r : 0.0f;
    } else if (shape == G8_SHAPE_TRI) {   /* three times the least of its barycentric weights: 1 at the centre */
        float r = f->w * 0.5f, k, wa, wb, wc, m;
        if (r <= 0.0f)
            return 0.0f;
        k = 2.0f / (3.0f * r);
        wa = 1.0f / 3.0f + k * dy;
        wb = 1.0f / 3.0f + k * (dx * 0.8660254f - dy * 0.5f);
        wc = 1.0f - wa - wb;
        m = wa < wb ? wa : wb;
        return 3.0f * (m < wc ? m : wc);
    } else {
        float hw = f->w * 0.5f, hh = f->h * 0.5f;
        float ex = hw - (dx < 0.0f ? -dx : dx), ey = hh - (dy < 0.0f ? -dy : dy);
        float inr = hw < hh ? hw : hh;
        return inr > 0.0f ? (ex < ey ? ex : ey) / inr : 0.0f;
    }
}

/* ----------------------------------------------------------------- setup --- */

void g8_page_init(g8_page *pg, g8_patch *p, float sr, g8_pool *pool, int base, struct g8_work *work)
{
    int i;
    pg->patch = p;
    pg->work = work;
    pg->pool = pool;
    pg->base = (int8_t)base;
    pg->nhit = 0;
    pg->out = 0;
    pg->sr = sr;
    pg->sample = 0;
    pg->tick = 0;
    pg->tfrac = 0.0f;
    pg->running = 1;
    pg->on_note = 0;
    g8_later_drop(work, owner_of(pg));
    g8_state_drop(work, owner_of(pg), -1);
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound_rt *s = &pg->srt[i];
        zero(s, sizeof *s);
        s->sus_type = -1;
        pg->notes[i] = 0;
        pg->last_vel[i] = 0.0f;
    }
    for (i = 0; i < G8_PAGE_FIELDS; i++)
        pg->fstate_type[i] = -1;
    zero(pg->ins_state, sizeof pg->ins_state);
}

static void sus_stop(g8_page *pg)
{
    int i;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound_rt *s = &pg->srt[i];
        s->sus_type = -1;
        s->sus_level = s->sus_prev = 0.0f;
        s->gl = s->gr = 0.0f;
    }
}

void g8_page_silence(g8_page *pg)
{
    int i;
    g8_pool_silence(pg->pool);
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    g8_later_drop(pg->work, owner_of(pg));
    pg->nhit = 0;
    sus_stop(pg);
}

void g8_page_stop_sound(g8_page *pg, int sound)
{
    int i;
    for (i = 0; i < pg->pool->cap; i++) {
        g8_voice *v = &pg->pool->v[i];
        if (v->owner == pg->base + sound) {
            v->stage = 0;
            v->gate = 0;
            v->level = 0.0f;
        }
    }
    if (sound >= 0 && sound < G8_PAGE_SOUNDS) {
        pg->srt[sound].sus_type = -1;
        pg->srt[sound].sus_level = pg->srt[sound].sus_prev = 0.0f;
        pg->srt[sound].gl = pg->srt[sound].gr = 0.0f;
        zero(pg->ins_state[sound], sizeof pg->ins_state[sound]);
    }
}

void g8_page_stop(g8_page *pg)
{
    int i;
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        g8_page_stop_sound(pg, i);
    for (i = 0; i < G8_RIPPLES; i++)
        pg->rip[i].live = 0;
    for (i = 0; i < G8_PAGE_FIELDS; i++)
        pg->fstate_type[i] = -1;
    g8_later_drop(pg->work, owner_of(pg));
    g8_state_drop(pg->work, owner_of(pg), -1);
    pg->nhit = 0;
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
    g8_later_drop(pg->work, owner_of(pg));
    pg->nhit = 0;
    pg->out = 0;
    sus_stop(pg);
    pg->sample += n;
    pg->tfrac += (float)n * tps;
    whole = (float)g8_floor_i(pg->tfrac);
    pg->tick += (uint32_t)whole;
    pg->tfrac -= whole;
}

int g8_page_voices(const g8_page *pg) { return g8_pool_active(pg->pool); }

void g8_page_hit(g8_page *pg, uint32_t tick, float tfrac, int32_t degree, float vel, uint32_t dur, int chain,
                 int ripple)
{
    g8_hit *h;
    if (pg->nhit >= G8_HITS)
        return;
    h = &pg->hit[pg->nhit++];
    h->tick = tick;
    h->tfrac = tfrac;
    h->degree = degree;
    h->vel = vel;
    h->dur = dur ? dur : 1u;
    h->chain = (uint8_t)chain;
    h->ripple = (uint8_t)(ripple != 0);
}

static float ripple_speed(const g8_page *pg)   /* world units a sample */
{
    return G8_RIPPLE_SPEED * pg->patch->tempo / (60.0f * pg->sr);
}

float g8_page_ripple_radius(const g8_page *pg, uint32_t samples) { return (float)samples * ripple_speed(pg); }

/* ---------------------------------------------------------------- events --- */

static g8_event *event_new(g8_page *pg)
{
    struct g8_work *w = pg->work;
    g8_event *e;
    if (w->nev >= G8_EVENTS)
        return 0;
    e = &w->ev[w->nev++];
    e->glide = 0.0f;
    e->flags = 0;
    e->owner = 0;
    return e;
}

void g8_page_key_on(g8_page *pg, int sound, float note, float vel)
{
    g8_event e;
    if (sound < 0 || sound >= G8_PAGE_SOUNDS || pg->patch->sound[sound].type < 0)
        return;
    e.tick = pg->tick;
    e.tfrac = pg->tfrac;
    e.dur = 0;
    e.pitch = note;
    e.vel = vel;
    e.glide = 0.0f;
    e.sound = (int8_t)sound;
    e.chain = 0;
    e.flags = G8_EV_HELD;
    g8_later_push(pg->work, &e, owner_of(pg), 1);
}

void g8_page_key_off(g8_page *pg, int sound, float note)
{
    int t;
    if (sound < 0 || sound >= G8_PAGE_SOUNDS || (t = pg->patch->sound[sound].type) < 0)
        return;
    if (!(g8_sound_types[t]->flags & G8_SOUND_SUSTAINED))
        g8_pool_off(pg->pool, g8_sound_types[t], pg->base + sound, note);
}

void g8_emit_f(const g8_field_ctx *c, int sound, uint32_t tick, float frac, int32_t degree, float vel,
               float dur_ticks)
{
    g8_page *pg = c->page;
    const g8_scale *sc;
    g8_event *e;
    float d;
    if (c->emit) {
        c->emit(c, sound, tick, frac, degree, vel, dur_ticks);
        return;
    }
    sc = &g8_scales[pg->patch->scale];
    if (!(e = event_new(pg)))
        return;
    e->tick = tick;
    e->tfrac = frac;
    d = dur_ticks / pg->tps;
    e->dur = d < 1.0f ? 1u : (uint32_t)d;
    e->pitch = (float)g8_index_midi(pg->srt[sound].root_index + degree, pg->patch->root, sc);
    e->vel = vel > 1.0f ? 1.0f : vel;
    e->sound = (int8_t)sound;
    e->chain = 0;
}

void g8_emit(const g8_field_ctx *c, int sound, uint32_t tick, int32_t degree, float vel, uint32_t dur_ticks)
{
    g8_emit_f(c, sound, tick, 0.0f, degree, vel, (float)dur_ticks);
}

/* sample offset in this block of a moment in ticks */
static uint32_t tick_offset(const g8_page *pg, uint32_t tick, float tfrac, uint32_t n)
{
    float t = (float)(int32_t)(tick - pg->t0) + (tfrac - pg->f0);
    int32_t off = g8_floor_i(t / pg->tps);
    return off < 0 ? 0u : off >= (int32_t)n ? n - 1u : (uint32_t)off;
}

/* -------------------------------------------------------------- the block --- */

/* where each object is in this block, its motion applied */
static void poses(g8_page *pg)
{
    g8_patch *p = pg->patch;
    float dx, dy, sc;
    int i;
    for (i = 0; i < G8_PAGE_FIELDS; i++) {
        const g8_field *f = &p->field[i];
        g8_pose *q = &pg->work->fpose[i];
        if (f->type < 0)
            continue;
        g8_motion_at(&f->mot, p->seed, f->id, pg->t0, pg->f0, &dx, &dy, &sc);
        q->x = f->x + dx;
        q->y = f->y + dy;
        q->w = f->w * sc;
        q->h = f->h * sc;
    }
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        const g8_sound *s = &p->sound[i];
        g8_pose *q = &pg->work->spose[i];
        if (s->type < 0)
            continue;
        g8_motion_at(&s->mot, p->seed, s->id, pg->t0, pg->f0, &dx, &dy, &sc);
        q->x = s->x + dx;
        q->y = s->y + dy;
        q->w = q->h = s->size * sc;
    }
}

static int32_t snap(float m, int32_t root, const g8_scale *sc) { return g8_index_midi(g8_nearest_index(m, root, sc), root, sc); }

static void place(g8_page *pg)
{
    g8_patch *p = pg->patch;
    const g8_scale *sc = &g8_scales[p->scale];
    int i, j, k;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound *s = &p->sound[i];
        g8_sound_rt *rt = &pg->srt[i];
        const g8_pose *sp = &pg->work->spose[i];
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
            const g8_pose *fp = &pg->work->fpose[j];
            const g8_field_type *ft;
            float loc[2 * G8_MAP_AXES];
            if (f->type < 0 || (ft = g8_field_types[f->type])->role != G8_ROLE_MAP)
                continue;
            if (!ft->locate(fp->w, fp->h, sp->x - fp->x, sp->y - fp->y, f->hnd, loc))
                continue;
            for (k = 0; k < ft->naxes; k++) {
                float lo = k < 2 ? f->axis_min[k] : ft->axis_min[k], hi = k < 2 ? f->axis_max[k] : ft->axis_max[k];
                float off = loc[2 * k], half = loc[2 * k + 1];
                float v = half > 0.0f ? (lo + hi) * 0.5f + off * (hi - lo) * 0.5f / half : (lo + hi) * 0.5f;
                switch (k < 2 ? f->axis_to[k] : ft->axis_to[k]) {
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
        rt->gain = sp->w / G8_UNITY_SIZE * (level != 0.0f ? g8_db_gain(level) : 1.0f);
        for (j = 0; j < t->nparams; j++)
            value[j] = g8_param_value(&t->params[j], g8_clampf(s->u[j], 0.0f, 1.0f));
        t->coefs(value, pg->sr, rt->coef);
        if (t->flags & G8_SOUND_SUSTAINED) {   /* on the scale, with an open chord on its note */
            int32_t base = g8_index_midi(rt->root_index, p->root, sc);
            rt->mod.pitch = (float)base;
            rt->mod.chord[0] = 0.0f;
            rt->mod.chord[1] = (float)(snap((float)base + 7.0f, p->root, sc) - base);
            rt->mod.chord[2] = (float)(snap((float)base + 14.0f, p->root, sc) - base);
            rt->mod.chord[3] = (float)(snap((float)base + 15.5f, p->root, sc) - base);
        }
    }
}

/* what every field of the page sees */
static void ctx_base(g8_page *pg, g8_field_ctx *c)
{
    g8_patch *p = pg->patch;
    c->page = pg;
    c->seed = p->seed;
    c->t0 = pg->t0;
    c->f0 = pg->f0;
    c->len = pg->len;
    c->tps = pg->tps;
    c->key = p->root;
    c->sc = &g8_scales[p->scale];
    c->steps = 0;
    c->big = 0;
    c->emit = 0;
    c->owner = 0;
}

static void ctx_field(g8_field_ctx *c, const g8_field *f, const g8_pose *fp, int32_t *state)
{
    c->id = f->id;
    c->h = f->hnd;
    c->steps = g8_field_steps_c(f);
    c->w = fp->w;
    c->hh = fp->h;
    c->bw = f->w;
    c->bh = f->h;
    c->state = state;
    c->big = 0;
}

int g8_chain(g8_field_ctx *c, const g8_field *fields, const g8_pose *poses, const int8_t *idx, const float *depth,
             int nt, int32_t *state, int stride, const g8_event *e, g8_event *out, int cap)
{
    g8_event tmp[G8_CHAIN];
    g8_event *cur = out, *nxt = tmp;
    int j, k, n = 1;
    if (cap > G8_CHAIN)
        cap = G8_CHAIN;
    out[0] = *e;
    for (j = 0; j < nt; j++) {
        const g8_field *f = &fields[idx[j]];
        g8_out o;
        if (f->type < 0)
            continue;
        ctx_field(c, f, &poses[idx[j]], state + idx[j] * stride);
        o.e = nxt;
        o.n = 0;
        o.cap = cap;
        for (k = 0; k < n; k++)
            g8_field_types[f->type]->transform(c, &cur[k], depth[j], &o);
        n = o.n;
        nxt = cur;
        cur = o.e;
        if (!n)
            return 0;
    }
    if (cur != out)
        for (k = 0; k < n; k++)
            out[k] = cur[k];
    return n;
}

/* a sustained sound's pitch through the transformers it is inside that move it, and its chord on the result */
static void sustained_pitch(g8_page *pg, int i)
{
    g8_patch *p = pg->patch;
    const g8_scale *sc = &g8_scales[p->scale];
    g8_sound_rt *rt = &pg->srt[i];
    g8_field_ctx c;
    float pitch = rt->mod.pitch;
    int32_t base;
    int j, moved = 0;
    ctx_base(pg, &c);
    for (j = 0; j < rt->ntrans; j++) {
        const g8_field *f = &p->field[rt->trans[j]];
        const g8_field_type *t = g8_field_types[f->type];
        if (!t->transform_pitch)
            continue;
        ctx_field(&c, f, &pg->work->fpose[rt->trans[j]], pg->fstate[rt->trans[j]]);
        pitch = t->transform_pitch(&c, pitch, rt->tdepth[j]);
        moved = 1;
    }
    if (!moved)
        return;
    base = g8_index_midi(g8_nearest_index(pitch, p->root, sc), p->root, sc);
    rt->mod.pitch = pitch;
    rt->mod.chord[0] = 0.0f;
    rt->mod.chord[1] = (float)(snap((float)base + 7.0f, p->root, sc) - base);
    rt->mod.chord[2] = (float)(snap((float)base + 14.0f, p->root, sc) - base);
    rt->mod.chord[3] = (float)(snap((float)base + 15.5f, p->root, sc) - base);
}

/* membership, the generators, and the fx: inserts and sends */
static void generate(g8_page *pg)
{
    g8_patch *p = pg->patch;
    g8_member m[G8_PAGE_SOUNDS];
    int i, j, b;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        g8_sound_rt *rt = &pg->srt[i];
        rt->driven = 0;
        rt->ntrans = 0;
        rt->nins = 0;
        for (b = 0; b < G8_NBUS; b++)
            rt->send[b] = 0.0f;
    }

    for (j = 0; j < G8_PAGE_FIELDS; j++) {
        const g8_field *f = &p->field[j];
        const g8_pose *fp = &pg->work->fpose[j];
        const g8_field_type *t;
        int nm = 0;
        if (pg->fstate_type[j] != f->type) {   /* a new field, or none: its state starts again */
            for (i = 0; i < G8_PAGE_SOUNDS; i++)
                pg->fstate[j][i] = 0;
            g8_state_drop(pg->work, owner_of(pg), j);
            pg->fstate_type[j] = f->type;
        }
        if (f->type < 0)
            continue;
        t = g8_field_types[f->type];
        if (t->role == G8_ROLE_MAP)
            continue;
        if (t->bus && pg->work)                 /* a bus takes its values from its fields, in layer order */
            t->bus_set(f->hnd, pg->work->bp[t->bus - 1], pg->work->have[t->bus - 1]);
        for (i = 0; i < G8_PAGE_SOUNDS; i++) {
            const g8_sound *s = &p->sound[i];
            const g8_pose *sp = &pg->work->spose[i];
            g8_sound_rt *rt = &pg->srt[i];
            float depth;
            if (s->type < 0 || (depth = g8_pose_depth(fp, t->shape, sp->x, sp->y)) <= 0.0f)
                continue;
            switch (t->role) {
            case G8_ROLE_GENERATOR: {
                float a = g8_atan2_turns(sp->x - fp->x, sp->y - fp->y);   /* clockwise from up */
                rt->driven = 1;
                m[nm].sound = (int8_t)i;
                m[nm].depth = depth;
                m[nm].angle = a < 0.0f ? a + 1.0f : a;
                m[nm].lx = sp->x - fp->x;
                m[nm].ly = sp->y - fp->y;
                m[nm].r = sp->w * 0.5f;
                m[nm].root = rt->root_index;
                nm++;
                break;
            }
            case G8_ROLE_TRANSFORMER:
                rt->trans[rt->ntrans] = (int8_t)j;
                rt->tdepth[rt->ntrans] = depth;
                rt->ntrans++;
                break;
            case G8_ROLE_FX:
                if (t->insert) {
                    rt->ins[rt->nins] = (int8_t)j;
                    rt->idepth[rt->nins] = depth;
                    rt->nins++;
                } else if (t->bus) {
                    float v = rt->send[t->bus - 1] + depth;
                    rt->send[t->bus - 1] = v < 1.0f ? v : 1.0f;
                }
                break;
            }
        }
        if (t->role == G8_ROLE_GENERATOR && nm && pg->running) {
            g8_field_ctx c;
            int fresh = 0;
            ctx_base(pg, &c);
            ctx_field(&c, f, fp, pg->fstate[j]);
            if (t->state && !(c.big = g8_state_get(pg->work, owner_of(pg), (uint8_t)j, t->state, &fresh)))
                continue;                       /* no room for its state: it rests */
            t->schedule(&c, m, nm);
        }
    }
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        if (p->sound[i].type >= 0 && pg->srt[i].ntrans &&
            (g8_sound_types[p->sound[i].type]->flags & G8_SOUND_SUSTAINED))
            sustained_pitch(pg, i);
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
            const g8_pose *sp = &pg->work->spose[j];
            g8_sound_rt *rt = &pg->srt[j];
            float d, vel;
            uint32_t at;
            int32_t off;
            g8_event *e;
            if (s->type < 0 || rt->driven || !g8_ripple_reaches(r, j, sp->x, sp->y, pg->s0, n, sps, &at, &d))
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
        }
    }
}

/* the master's hits: each plays every sound of the instrument at its own note, the degree above it; a hit from a
 * ripple plays only the sounds no generator drives, as a ripple within the page does */
static void hits(g8_page *pg)
{
    g8_patch *p = pg->patch;
    const g8_scale *sc = &g8_scales[p->scale];
    int i, j;
    for (i = 0; i < pg->nhit; i++) {
        const g8_hit *h = &pg->hit[i];
        for (j = 0; j < G8_PAGE_SOUNDS; j++) {
            g8_event *e;
            if (p->sound[j].type < 0 || (h->ripple && pg->srt[j].driven) || !(e = event_new(pg)))
                continue;
            e->tick = h->tick;
            e->tfrac = h->tfrac;
            e->dur = h->dur;
            e->pitch = (float)g8_index_midi(pg->srt[j].root_index + h->degree, p->root, sc);
            e->vel = h->vel;
            e->sound = (int8_t)j;
            e->chain = h->chain;
        }
    }
    pg->nhit = 0;
}

/* transformers change, add or drop each new note; what lands beyond this block waits in the work's queue; then the
 * notes are put in time order */
static void transform_and_sort(g8_page *pg, uint32_t n)
{
    g8_patch *p = pg->patch;
    struct g8_work *w = pg->work;
    g8_event out[G8_CHAIN];
    g8_field_ctx c;
    int i, j, k, nin = w->nev, kept = 0;
    ctx_base(pg, &c);
    for (i = 0; i < nin; i++) {
        g8_event e = w->ev[i];
        g8_sound_rt *rt = &pg->srt[e.sound];
        int no, placed = 0;
        w->ev[i].sound = -1;
        if (!rt->ntrans || (e.flags & (G8_EV_HELD | G8_EV_DONE))) {
            out[0] = e;
            no = 1;
        } else {
            no = g8_chain(&c, p->field, w->fpose, rt->trans, rt->tdepth, rt->ntrans, &pg->fstate[0][0],
                          G8_PAGE_SOUNDS, &e, out, G8_CHAIN);
        }
        for (k = 0; k < no; k++) {
            g8_event *o = &out[k];
            o->flags |= G8_EV_DONE;
            if ((float)(int32_t)(o->tick - pg->t0) + o->tfrac - pg->f0 >= pg->len)
                g8_later_push(w, o, owner_of(pg), 0);
            else if (!placed) {
                w->ev[i] = *o;
                placed = 1;
            } else if (w->nev < G8_EVENTS) {
                w->ev[w->nev++] = *o;
            }
        }
    }
    for (i = 0; i < w->nev; i++) {
        if (w->ev[i].sound < 0)
            continue;
        w->ev[kept] = w->ev[i];
        w->ev_off[kept] = (uint16_t)tick_offset(pg, w->ev[i].tick, w->ev[i].tfrac, n);
        kept++;
    }
    w->nev = kept;
    for (i = 1; i < kept; i++) {   /* stable: notes at one moment keep the order they were made in */
        g8_event e = w->ev[i];
        uint16_t o = w->ev_off[i];
        for (j = i; j > 0 && w->ev_off[j - 1] > o; j--) {
            w->ev[j] = w->ev[j - 1];
            w->ev_off[j] = w->ev_off[j - 1];
        }
        w->ev[j] = e;
        w->ev_off[j] = o;
    }
}

static void ripple_emit(g8_page *pg, int sound, uint32_t at, float vel, int chain)
{
    const g8_pose *sp = &pg->work->spose[sound];
    const g8_sound_rt *rt = &pg->srt[sound];
    if (chain >= G8_MAX_CHAIN || rt->reach <= 0.0f)
        return;
    g8_ripple_start(g8_ripple_slot(pg->rip, G8_RIPPLES), sp->x, sp->y, at, rt->reach * sp->w, vel, sound, chain);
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
    pg->notes[e->sound]++;
    pg->last_vel[e->sound] = e->vel;
    if (pg->on_note)
        pg->on_note(pg->on_note_ctx, e->sound, at, e->pitch, e->vel, e->chain);
    if (t->flags & G8_SOUND_SUSTAINED) {   /* a note to a sustained sound is an accent: no voice, no ripple */
        if (pg->srt[e->sound].sus_type == s->type)
            t->sus_accent(&pg->sus[e->sound], e->vel);
        return;
    }
    v = g8_pool_pick(pg->pool);
    g8_pool_start(pg->pool, v, t, pg->srt[e->sound].coef, pg->sr, pg->base + e->sound, e->pitch, e->vel);
    if (e->glide > 0.0f && t->retune && pg->srt[e->sound].last_note > 0.0f) {   /* in from its last note */
        float len = e->glide / pg->tps;
        v->gl_from = pg->srt[e->sound].last_note;
        v->gl_len = v->gl_left = len < 1.0f ? 1u : (uint32_t)len;
        t->retune(v, v->gl_from, pg->sr);
    }
    pg->srt[e->sound].last_note = e->pitch;
    if (!(e->flags & G8_EV_HELD)) {
        v->timed = 1;
        v->off_at = at + (e->dur ? e->dur : 1u);
    }
    ripple_emit(pg, e->sound, at, e->vel, e->chain);
    if (!pg->out || e->vel > pg->out_vel) {
        pg->out = 1;
        pg->out_at = at;
        pg->out_vel = e->vel;
        pg->out_chain = e->chain;
    }
}

/* the pool's voices from a to b, each into its sound's own buffer */
static void voices(g8_page *pg, uint32_t a, uint32_t b, uint8_t *active)
{
    struct g8_work *w = pg->work;
    int i;
    for (i = 0; i < pg->pool->cap; i++) {
        g8_voice *v = &pg->pool->v[i];
        const g8_sound *s;
        const g8_sound_type *t;
        int o = v->owner - pg->base;
        if (!v->stage || o < 0 || o >= G8_PAGE_SOUNDS)
            continue;
        s = &pg->patch->sound[o];
        if (s->type < 0 || (g8_sound_types[s->type]->flags & G8_SOUND_SUSTAINED)) {
            v->stage = 0;
            continue;
        }
        t = g8_sound_types[s->type];
        if (v->gl_len && t->retune) {   /* gliding: the pitch at the middle of this stretch */
            uint32_t d = b - a < v->gl_left ? b - a : v->gl_left;
            float k = ((float)v->gl_left - 0.5f * (float)d) / (float)v->gl_len;
            t->retune(v, v->gl_left ? v->note + (v->gl_from - v->note) * k : v->note, pg->sr);
            if (!v->gl_left)
                v->gl_len = 0;
            v->gl_left -= d;
        }
        t->render(v, pg->srt[o].coef, w->sb[o][0] + a, (t->flags & G8_SOUND_STEREO) ? w->sb[o][1] + a : 0, b - a);
        active[o] = 1;
    }
}

/* the sustained sounds: each its own voice for the whole block, fading in while its page plays */
static void sustained(g8_page *pg, uint32_t n, uint8_t *active)
{
    g8_patch *p = pg->patch;
    float up = (float)n / (SUS_FADE_IN * pg->sr), down = (float)n / (SUS_FADE_OUT * pg->sr);
    int i;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        const g8_sound *s = &p->sound[i];
        g8_sound_rt *rt = &pg->srt[i];
        const g8_sound_type *t;
        g8_sus *v = &pg->sus[i];
        rt->sus_prev = rt->sus_level;
        if (s->type < 0 || !((t = g8_sound_types[s->type])->flags & G8_SOUND_SUSTAINED)) {
            rt->sus_type = -1;
            rt->sus_level = 0.0f;
            continue;
        }
        if (rt->sus_type != s->type) {     /* a new sustained sound: its voice starts from silence */
            v->seed = p->seed;
            v->id = g8_hash32((uint32_t)s->id + 1u);
            v->t = 0;
            v->sr = pg->sr;
            t->sus_init(v);
            rt->sus_type = s->type;
            rt->sus_level = rt->sus_prev = 0.0f;
        }
        v->seed = p->seed;
        if (pg->running)
            rt->sus_level = rt->sus_level + up < 1.0f ? rt->sus_level + up : 1.0f;
        else
            rt->sus_level = rt->sus_level - down > 0.0f ? rt->sus_level - down : 0.0f;
        if (rt->sus_level <= 0.0f && rt->sus_prev <= 0.0f)
            continue;
        t->sus_render(v, rt->coef, &rt->mod, pg->work->sb[i][0], pg->work->sb[i][1], n);
        active[i] = 1;
    }
}

/* each sound through its inserts, then gain and pan (ramped across the block) into the mix and its sends */
static void finish(g8_page *pg, float *l, float *r, uint32_t n, const uint8_t *active)
{
    g8_patch *p = pg->patch;
    struct g8_work *w = pg->work;
    float inv = 1.0f / (float)n;
    int i, j, b;
    for (i = 0; i < G8_PAGE_SOUNDS; i++) {
        const g8_sound *s = &p->sound[i];
        g8_sound_rt *rt = &pg->srt[i];
        const g8_sound_type *t;
        float g, a, gl, gr, dl, dr, l0, r0, *sl, *sr;
        int stereo;
        uint32_t k;
        if (s->type < 0) {
            rt->gl = rt->gr = 0.0f;
            continue;
        }
        t = g8_sound_types[s->type];
        g = rt->gain * ((t->flags & G8_SOUND_SUSTAINED) ? rt->sus_level : 1.0f);
        a = (rt->pan + 1.0f) * 0.125f;   /* equal-power pan */
        gl = g * g8_sin_turns(a + 0.25f);
        gr = g * g8_sin_turns(a);
        if (!active[i]) {
            rt->gl = gl;
            rt->gr = gr;
            for (b = 0; b < G8_NBUS; b++)
                rt->send_prev[b] = rt->send[b];
            continue;
        }
        stereo = (t->flags & G8_SOUND_STEREO) != 0;
        sl = w->sb[i][0];
        sr = stereo ? w->sb[i][1] : sl;
        for (j = 0; j < rt->nins; j++) {
            const g8_field *f = &p->field[rt->ins[j]];
            g8_field_types[f->type]->insert(f->hnd, rt->idepth[j], pg->ins_state[i][rt->ins[j]], sl,
                                            stereo ? sr : 0, n, pg->sr);
        }
        dl = (gl - rt->gl) * inv;
        dr = (gr - rt->gr) * inv;
        l0 = rt->gl + dl;
        r0 = rt->gr + dr;
        for (k = 0; k < n; k++) {
            l[k] += sl[k] * l0;
            r[k] += sr[k] * r0;
            l0 += dl;
            r0 += dr;
        }
        for (b = 0; b < G8_NBUS; b++) {   /* sends: parallel, as much as its depth, ramped */
            float sv = rt->send_prev[b], ds = (rt->send[b] - sv) * inv, *bl = w->bus[b][0], *br = w->bus[b][1];
            if (sv <= 0.0f && rt->send[b] <= 0.0f)
                continue;
            l0 = rt->gl + dl;
            r0 = rt->gr + dr;
            for (k = 0; k < n; k++) {
                sv += ds;
                bl[k] += sl[k] * l0 * sv;
                br[k] += sr[k] * r0 * sv;
                l0 += dl;
                r0 += dr;
            }
            w->sent[b] = 1;
            rt->send_prev[b] = rt->send[b];
        }
        rt->gl = gl;
        rt->gr = gr;
    }
}

void g8_page_render(g8_page *pg, float *l, float *r, uint32_t n)
{
    if (n > G8_BLOCK_MAX)
        n = G8_BLOCK_MAX;
    g8_page_mix(pg, l, r, n);
    g8_fx_run(pg->work, l, r, n, pg->sr, pg->patch->tempo);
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
    struct g8_work *w = pg->work;
    uint8_t active[G8_PAGE_SOUNDS] = {0};
    float whole;
    uint32_t pos = 0, k, t = g8_prof_now(w);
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
    w->nev = g8_later_take(w, owner_of(pg), pg->t0, pg->f0, pg->len, w->ev, G8_EVENTS);
    poses(pg);
    place(pg);
    generate(pg);
    ripple_arrivals(pg, n);
    hits(pg);
    transform_and_sort(pg, n);
    g8_prof_mark(w, G8_PROF_NOTES, &t);

    for (k = 0; k < n; k++)
        l[k] = r[k] = 0.0f;
    for (i = 0; i < G8_PAGE_SOUNDS; i++)
        for (k = 0; k < n; k++)
            w->sb[i][0][k] = w->sb[i][1][k] = 0.0f;
    while (pos < n) {
        uint32_t next = n;
        for (i = 0; i < pg->pool->cap; i++) {   /* gates that close now, before notes that start now */
            g8_voice *v = &pg->pool->v[i];
            int o = v->owner - pg->base;
            if (o < 0 || o >= G8_PAGE_SOUNDS)
                continue;
            if (v->stage && v->gate && v->timed && (int32_t)(v->off_at - (pg->s0 + pos)) <= 0) {
                const g8_sound_type *t = p->sound[o].type < 0 ? 0 : g8_sound_types[p->sound[o].type];
                v->gate = 0;
                if (t && t->note_off)
                    t->note_off(v);
                else
                    v->stage = 0;   /* its sound is gone, or is sustained now */
            }
        }
        while (ei < w->nev && w->ev_off[ei] <= pos)
            start(pg, &w->ev[ei++], pos);
        if (ei < w->nev)
            next = w->ev_off[ei];
        for (i = 0; i < pg->pool->cap; i++) {
            const g8_voice *v = &pg->pool->v[i];
            int32_t d = (int32_t)(v->off_at - pg->s0);
            if (v->owner - pg->base < 0 || v->owner - pg->base >= G8_PAGE_SOUNDS)
                continue;
            if (v->stage && v->gate && v->timed && d > (int32_t)pos && d < (int32_t)next)
                next = (uint32_t)d;
        }
        voices(pg, pos, next, active);
        pos = next;
    }
    w->nev = 0;
    g8_prof_mark(w, G8_PROF_VOICES, &t);
    sustained(pg, n, active);
    g8_prof_mark(w, G8_PROF_SUSTAINED, &t);
    finish(pg, l, r, n, active);
    g8_prof_mark(w, G8_PROF_MIX, &t);
    pg->sample += n;
    pg->tfrac += pg->len;
    whole = (float)g8_floor_i(pg->tfrac);
    pg->tick += (uint32_t)whole;
    pg->tfrac -= whole;
}
