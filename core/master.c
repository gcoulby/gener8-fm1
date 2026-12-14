/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "master.h"
#include "fx.h"
#include "g8math.h"
#include "music.h"
#include "presets.h"

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

/* ------------------------------------------------------------- the patch --- */

void g8_master_clear(g8_master_patch *mp)
{
    int i;
    zero(mp, sizeof *mp);
    mp->seed = 2024u;
    mp->tempo = 64.0f;
    mp->root = 2;
    for (i = 0; i < G8_MASTER_FIELDS; i++)
        mp->field[i].type = -1;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_place *pl = &mp->place[i];
        g8_patch_clear(&mp->inst[i]);
        pl->size = G8_UNITY_SIZE;
        pl->reach = G8_RIPPLE_REACH;
        pl->id = (uint8_t)(201 + i);
        g8_motion_clear(&pl->mot);
    }
}

g8_field *g8_master_field(g8_master_patch *mp, int i, int type, float x, float y)
{
    if (i < 0 || i >= G8_MASTER_FIELDS || type < 0 || type >= g8_nfield_types)
        return 0;
    g8_field_init(&mp->field[i], type, (uint8_t)(1 + i), x, y);
    return &mp->field[i];
}

g8_patch *g8_inst_new(g8_master_patch *mp, int i, float x, float y)
{
    g8_patch *p;
    g8_field *f;
    g8_place *pl;
    if (i < 0 || i >= G8_INSTRUMENTS)
        return 0;
    p = &mp->inst[i];
    pl = &mp->place[i];
    g8_patch_clear(p);
    f = g8_patch_field(p, 0, g8_field_type_find("XY"), 1, 0.0f, 0.0f);
    if (f) {   /* Gener8's map: a tenth of a semitone a world unit up the page, pan across */
        f->axis_min[0] = -0.5f;
        f->axis_max[0] = 0.5f;
        f->axis_min[1] = 36.0f;
        f->axis_max[1] = 84.0f;
    }
    pl->x = x;
    pl->y = y;
    pl->size = G8_UNITY_SIZE;
    pl->reach = G8_RIPPLE_REACH;
    pl->id = (uint8_t)(201 + i);
    g8_motion_clear(&pl->mot);
    return p;
}

int g8_inst_live(const g8_master_patch *mp, int i)
{
    int j;
    for (j = 0; j < G8_PAGE_SOUNDS; j++)
        if (mp->inst[i].sound[j].type >= 0)
            return 1;
    return 0;
}

void g8_master_patch_default(g8_master_patch *mp) { g8_preset_load(mp, G8_PRESET_CHOIR); }

/* ----------------------------------------------------------------- setup --- */

void g8_master_init(g8_master *m, g8_master_patch *mp, float sr, struct g8_work *work)
{
    int i;
    m->mp = mp;
    m->sr = sr;
    m->work = work;
    g8_work_init(work);
    m->sample = 0;
    m->tick = 0;
    m->tfrac = 0.0f;
    m->running = 1;
    g8_pool_init(&m->pool, G8_MASTER_VOICES);
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_page_init(&m->page[i], &mp->inst[i], sr, &m->pool, i * G8_PAGE_SOUNDS, work);
        zero(&m->irt[i], sizeof m->irt[i]);
        m->hits[i] = 0;
    }
    for (i = 0; i < G8_MASTER_FIELDS; i++)
        m->fstate_type[i] = -1;
    zero(m->ins_state, sizeof m->ins_state);
    for (i = 0; i < G8_MASTER_RIPPLES; i++)
        m->rip[i].live = 0;
}

void g8_master_silence(g8_master *m)
{
    int i;
    for (i = 0; i < G8_INSTRUMENTS; i++)
        g8_page_silence(&m->page[i]);
    for (i = 0; i < G8_MASTER_RIPPLES; i++)
        m->rip[i].live = 0;
    g8_later_drop(m->work, G8_OWNER_MASTER);
    g8_fx_silence(m->work);
}

void g8_master_stop_field(g8_master *m, int j)
{
    int i;
    if (j < 0 || j >= G8_MASTER_FIELDS)
        return;
    m->fstate_type[j] = -1;
    g8_state_drop(m->work, G8_OWNER_MASTER, j);
    for (i = 0; i < G8_INSTRUMENTS; i++)
        zero(m->ins_state[i][j], sizeof m->ins_state[i][j]);
}

void g8_master_stop(g8_master *m)
{
    int i;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_page_stop(&m->page[i]);
        m->irt[i].answered = 0;
    }
    for (i = 0; i < G8_MASTER_FIELDS; i++)
        g8_master_stop_field(m, i);
    for (i = 0; i < G8_MASTER_RIPPLES; i++)
        m->rip[i].live = 0;
    g8_later_drop(m->work, G8_OWNER_MASTER);
}

/* -------------------------------------------------------------- the block --- */

static void poses(g8_master *m)
{
    g8_master_patch *mp = m->mp;
    float dx, dy, sc;
    int i;
    for (i = 0; i < G8_MASTER_FIELDS; i++) {
        const g8_field *f = &mp->field[i];
        g8_pose *q = &m->fpose[i];
        if (f->type < 0)
            continue;
        g8_motion_at(&f->mot, mp->seed, f->id, m->t0, m->f0, &dx, &dy, &sc);
        q->x = f->x + dx;
        q->y = f->y + dy;
        q->w = f->w * sc;
        q->h = f->h * sc;
    }
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        const g8_place *pl = &mp->place[i];
        g8_pose *q = &m->ipose[i];
        g8_motion_at(&pl->mot, mp->seed, pl->id, m->t0, m->f0, &dx, &dy, &sc);
        q->x = pl->x + dx;
        q->y = pl->y + dy;
        q->w = q->h = pl->size * sc;
    }
}

/* what every master field sees */
static void ctx_base(g8_master *m, g8_field_ctx *c)
{
    g8_master_patch *mp = m->mp;
    c->page = 0;
    c->seed = mp->seed;
    c->t0 = m->t0;
    c->f0 = m->f0;
    c->len = m->len;
    c->tps = m->tps;
    c->key = mp->root;
    c->sc = &g8_scales[mp->scale];
    c->steps = 0;
    c->big = 0;
    c->emit = 0;
    c->owner = 0;
}

/* The master's notes are degrees, an instrument playing every sound that many scale steps above its own note; its
 * transformers see each as a note on middle C's place in the key, so a pitch they move is a degree moved */
static int32_t base_index(const g8_master *m)
{
    return g8_nearest_index((float)G8_Y0_MIDI, m->mp->root, &g8_scales[m->mp->scale]);
}

static int32_t degree_of(const g8_master *m, float pitch)
{
    return g8_nearest_index(pitch, m->mp->root, &g8_scales[m->mp->scale]) - base_index(m);
}

static void hit_now(g8_master *m, const g8_event *e)
{
    m->hits[e->sound]++;
    g8_page_hit(&m->page[e->sound], e->tick, e->tfrac, degree_of(m, e->pitch), e->vel, e->dur, e->chain,
                (e->flags & G8_EV_RIPPLE) != 0);
}

/* the master plays instrument i at tick + tfrac: through the master transformers it is inside, then into its page;
 * what lands beyond this block waits in the work's queue */
static void hit(g8_master *m, int i, uint32_t tick, float tfrac, int32_t degree, float vel, uint32_t dur, int chain,
                int ripple)
{
    g8_master_patch *mp = m->mp;
    g8_inst_rt *rt = &m->irt[i];
    g8_event e, out[G8_CHAIN];
    g8_field_ctx c;
    int k, n = 1;
    e.tick = tick;
    e.tfrac = tfrac;
    e.dur = dur;
    e.pitch = (float)g8_index_midi(base_index(m) + degree, mp->root, &g8_scales[mp->scale]);
    e.vel = vel;
    e.glide = 0.0f;
    e.sound = (int8_t)i;
    e.chain = (uint8_t)chain;
    e.flags = (uint8_t)(ripple ? G8_EV_RIPPLE : 0u);
    e.owner = 0;
    if (rt->ntrans) {
        ctx_base(m, &c);
        n = g8_chain(&c, mp->field, m->fpose, rt->trans, rt->tdepth, rt->ntrans, &m->fstate[0][0], G8_INSTRUMENTS,
                     &e, out, G8_CHAIN);
    } else {
        out[0] = e;
    }
    for (k = 0; k < n; k++) {
        out[k].flags |= G8_EV_DONE;
        if ((float)(int32_t)(out[k].tick - m->t0) + out[k].tfrac - m->f0 >= m->len)
            g8_later_push(m->work, &out[k], G8_OWNER_MASTER, 0);
        else
            hit_now(m, &out[k]);
    }
}

/* a master generator's note: a hit on the instrument inside it */
static void emit(const g8_field_ctx *c, int i, uint32_t tick, float frac, int32_t degree, float vel, float dur_ticks)
{
    g8_master *m = (g8_master *)c->owner;
    float d = dur_ticks / m->tps;
    hit(m, i, tick, frac, degree, vel > 1.0f ? 1.0f : vel, d < 1.0f ? 1u : (uint32_t)d, 0, 0);
}

/* the master's notes that waited for this block */
static void due(g8_master *m)
{
    g8_event e[G8_HITS * 2];
    int k, n = g8_later_take(m->work, G8_OWNER_MASTER, m->t0, m->f0, m->len, e, G8_HITS * 2);
    for (k = 0; k < n; k++)
        if (g8_inst_live(m->mp, e[k].sound))
            hit_now(m, &e[k]);
}

/* the instruments inside master generator j */
static int members(g8_master *m, int j, g8_member *mem)
{
    const g8_pose *fp = &m->fpose[j];
    const g8_field_type *t = g8_field_types[m->mp->field[j].type];
    int i, nm = 0;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        const g8_pose *ip = &m->ipose[i];
        float depth, a;
        if (!g8_inst_live(m->mp, i) || (depth = g8_pose_depth(fp, t->shape, ip->x, ip->y)) <= 0.0f)
            continue;
        a = g8_atan2_turns(ip->x - fp->x, ip->y - fp->y);
        mem[nm].sound = (int8_t)i;
        mem[nm].depth = depth;
        mem[nm].angle = a < 0.0f ? a + 1.0f : a;
        mem[nm].lx = ip->x - fp->x;
        mem[nm].ly = ip->y - fp->y;
        mem[nm].r = ip->w * 0.5f;
        mem[nm].root = base_index(m);
        nm++;
    }
    return nm;
}

/* membership in the master fields and the buses' values (before any page's, so the master's win); then the
 * generators, once every instrument knows the transformers it is inside */
static void generate(g8_master *m)
{
    g8_master_patch *mp = m->mp;
    g8_member mem[G8_INSTRUMENTS];
    int i, j, b;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_inst_rt *rt = &m->irt[i];
        rt->driven = 0;
        rt->ntrans = 0;
        rt->nins = 0;
        for (b = 0; b < G8_NBUS; b++)
            rt->send[b] = 0.0f;
    }
    for (j = 0; j < G8_MASTER_FIELDS; j++) {
        const g8_field *f = &mp->field[j];
        const g8_pose *fp = &m->fpose[j];
        const g8_field_type *t;
        if (m->fstate_type[j] != f->type) {   /* a new field, or none: its state starts again */
            for (i = 0; i < G8_INSTRUMENTS; i++)
                m->fstate[j][i] = 0;
            g8_state_drop(m->work, G8_OWNER_MASTER, j);
            m->fstate_type[j] = f->type;
        }
        if (f->type < 0)
            continue;
        t = g8_field_types[f->type];
        if (t->role == G8_ROLE_MAP)
            continue;
        if (t->bus)
            t->bus_set(f->hnd, m->work->bp[t->bus - 1], m->work->have[t->bus - 1]);
        for (i = 0; i < G8_INSTRUMENTS; i++) {
            const g8_pose *ip = &m->ipose[i];
            g8_inst_rt *rt = &m->irt[i];
            float depth;
            if (!g8_inst_live(mp, i) || (depth = g8_pose_depth(fp, t->shape, ip->x, ip->y)) <= 0.0f)
                continue;
            switch (t->role) {
            case G8_ROLE_GENERATOR:
                rt->driven = 1;
                break;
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
    }
    for (j = 0; j < G8_MASTER_FIELDS && m->running; j++) {
        const g8_field *f = &mp->field[j];
        const g8_field_type *t;
        g8_field_ctx c;
        int fresh, nm;
        if (f->type < 0 || (t = g8_field_types[f->type])->role != G8_ROLE_GENERATOR || !(nm = members(m, j, mem)))
            continue;
        ctx_base(m, &c);
        c.id = f->id;
        c.h = f->hnd;
        c.steps = g8_field_steps_c(f);
        c.w = m->fpose[j].w;
        c.hh = m->fpose[j].h;
        c.bw = f->w;
        c.bh = f->h;
        c.state = m->fstate[j];
        c.emit = emit;
        c.owner = m;
        if (t->state && !(c.big = g8_state_get(m->work, G8_OWNER_MASTER, (uint8_t)j, t->state, &fresh)))
            continue;                       /* no room for its state: it rests */
        t->schedule(&c, mem, nm);
    }
}

/* master ripples that reach an instrument in this block play it */
static void arrivals(g8_master *m)
{
    g8_master_patch *mp = m->mp;
    float sps = G8_RIPPLE_SPEED * mp->tempo / (60.0f * m->sr);
    float refr = G8_REFRACTORY_BEATS * 60.0f / mp->tempo * m->sr;
    float dur = (float)(G8_PPQ / 8u) / m->tps;
    int i, q;
    for (i = 0; i < G8_MASTER_RIPPLES; i++) {
        g8_ripple *r = &m->rip[i];
        if (!g8_ripple_travels(r, m->s0, sps))
            continue;
        for (q = 0; q < G8_INSTRUMENTS; q++) {
            const g8_pose *ip = &m->ipose[q];
            g8_inst_rt *rt = &m->irt[q];
            uint32_t at;
            float d, vel;
            if (!g8_inst_live(mp, q) || rt->driven || !g8_ripple_reaches(r, q, ip->x, ip->y, m->s0, m->n, sps, &at, &d))
                continue;
            if (rt->answered && (float)(int32_t)(at - rt->last_ripple) < refr)
                continue;
            vel = g8_ripple_vel(r, d);
            if (vel < 0.05f)
                continue;
            rt->answered = 1;
            rt->last_ripple = at;
            {   /* the moment it arrives, in ticks */
                float t = m->f0 + (float)(int32_t)(at - m->s0) * m->tps;
                int32_t whole = g8_floor_i(t);
                hit(m, q, m->t0 + (uint32_t)whole, t - (float)whole, 0, vel, dur < 1.0f ? 1u : (uint32_t)dur,
                    r->chain + 1, 1);
            }
        }
    }
}

/* instrument i's sound (in m->l, m->r) through the master inserts it is inside, then placed: its level by its size,
 * panned by where it sits (the canvas's edges hard left and right), into the mix and its sends */
static void place(g8_master *m, int i, float *l, float *r, uint32_t n)
{
    g8_master_patch *mp = m->mp;
    g8_inst_rt *rt = &m->irt[i];
    const g8_pose *ip = &m->ipose[i];
    struct g8_work *w = m->work;
    float inv = 1.0f / (float)n, pan, g, gl, gr, dl, dr, l0, r0;
    uint32_t k;
    int j, b;
    for (j = 0; j < rt->nins; j++) {
        const g8_field *f = &mp->field[rt->ins[j]];
        g8_field_types[f->type]->insert(f->hnd, rt->idepth[j], m->ins_state[i][rt->ins[j]], m->l, m->r, n, m->sr);
    }
    pan = g8_clampf(ip->x / (G8_MASTER_W * 0.5f), -1.0f, 1.0f);
    g = ip->w / G8_UNITY_SIZE;
    gl = g * (pan > 0.0f ? 1.0f - pan : 1.0f);
    gr = g * (pan < 0.0f ? 1.0f + pan : 1.0f);
    dl = (gl - rt->gl) * inv;
    dr = (gr - rt->gr) * inv;
    l0 = rt->gl + dl;
    r0 = rt->gr + dr;
    for (k = 0; k < n; k++) {
        l[k] += m->l[k] * l0;
        r[k] += m->r[k] * r0;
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
            bl[k] += m->l[k] * l0 * sv;
            br[k] += m->r[k] * r0 * sv;
            l0 += dl;
            r0 += dr;
        }
        w->sent[b] = 1;
    }
    for (b = 0; b < G8_NBUS; b++)
        rt->send_prev[b] = rt->send[b];
    rt->gl = gl;
    rt->gr = gr;
}

void g8_master_render(g8_master *m, float *l, float *r, uint32_t n)
{
    g8_master_patch *mp = m->mp;
    float whole;
    uint32_t k, t = g8_prof_now(m->work);
    int i;
    if (n > G8_BLOCK_MAX)
        n = G8_BLOCK_MAX;
    mp->tempo = g8_clampf(mp->tempo, 20.0f, 300.0f);
    if (mp->scale >= (uint8_t)g8_nscales)
        mp->scale = 0;
    if (mp->root > 11)
        mp->root = 0;
    m->s0 = m->sample;
    m->t0 = m->tick;
    m->f0 = m->tfrac;
    m->n = n;
    m->tps = mp->tempo * (float)G8_PPQ / (60.0f * m->sr);
    m->len = (float)n * m->tps;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_patch *p = &mp->inst[i];
        p->tempo = mp->tempo;
        p->root = mp->root;
        p->scale = mp->scale;
        p->seed = mp->seed + (uint32_t)i * 7919u;   /* each instrument its own choices */
        m->page[i].running = m->running;
    }
    g8_fx_begin(m->work);
    poses(m);
    due(m);
    generate(m);
    arrivals(m);
    g8_prof_mark(m->work, G8_PROF_NOTES, &t);
    for (k = 0; k < n; k++)
        l[k] = r[k] = 0.0f;
    for (i = 0; i < G8_INSTRUMENTS; i++) {
        g8_page *pg = &m->page[i];
        const g8_pose *ip = &m->ipose[i];
        if (!g8_inst_live(mp, i)) {
            g8_page_idle(pg, n);
            m->irt[i].gl = m->irt[i].gr = 0.0f;
            continue;
        }
        g8_page_mix(pg, m->l, m->r, n);
        t = g8_prof_now(m->work);
        place(m, i, l, r, n);
        g8_prof_mark(m->work, G8_PROF_MIX, &t);
        if (pg->out && pg->out_chain < G8_MAX_CHAIN && mp->place[i].reach > 0.0f)
            g8_ripple_start(g8_ripple_slot(m->rip, G8_MASTER_RIPPLES), ip->x, ip->y, pg->out_at,
                            mp->place[i].reach * ip->w, pg->out_vel, i, pg->out_chain);
    }
    g8_fx_end(m->work, l, r, n, m->sr, mp->tempo);
    g8_master_out(l, r, n);
    m->sample += n;
    m->tfrac += m->len;
    whole = (float)g8_floor_i(m->tfrac);
    m->tick += (uint32_t)whole;
    m->tfrac -= whole;
}
