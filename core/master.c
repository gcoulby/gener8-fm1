/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
#include "master.h"
#include "fx.h"
#include "g8math.h"
#include "presets.h"

void g8_master_patch_default(g8_master_patch *mp)
{
    static const g8_slot SLOT[G8_PAGES] = {
        {-220.0f, 40.0f, 400.0f, G8_SLOT_RUN, {0}},
        {-30.0f, -60.0f, 400.0f, G8_SLOT_OFF, {0}},
        {170.0f, 90.0f, 400.0f, G8_SLOT_OFF, {0}},
        {250.0f, -150.0f, 400.0f, G8_SLOT_OFF, {0}},
    };
    int i;
    for (i = 0; i < G8_PAGES; i++) {
        mp->slot[i] = SLOT[i];
        g8_preset_load(&mp->page[i], i % G8_NPRESETS);
    }
    mp->seed = 2024u;
    mp->tempo = mp->page[0].tempo;   /* the first page's tempo and key */
    mp->root = mp->page[0].root;
    mp->scale = mp->page[0].scale;
    mp->rsv[0] = mp->rsv[1] = 0;
}

void g8_master_init(g8_master *m, g8_master_patch *mp, float sr, struct g8_work *work)
{
    int i;
    m->mp = mp;
    m->sr = sr;
    m->work = work;
    g8_work_init(work);
    m->sample = 0;
    m->running = 1;
    g8_pool_init(&m->pool, G8_MASTER_VOICES);
    for (i = 0; i < G8_PAGES; i++) {
        g8_page_init_shared(&m->page[i], &mp->page[i], sr, &m->pool, i * G8_PAGE_SOUNDS, work);
        m->kicked[i] = 0;
        m->kicks[i] = 0;
        m->kick_vel[i] = 0.0f;
    }
    for (i = 0; i < G8_MASTER_RIPPLES; i++)
        m->rip[i].live = 0;
}

void g8_master_silence(g8_master *m)
{
    int i;
    for (i = 0; i < G8_PAGES; i++)
        g8_page_silence(&m->page[i]);
    for (i = 0; i < G8_MASTER_RIPPLES; i++)
        m->rip[i].live = 0;
    g8_fx_silence(m->work);
}

/* ripples from other pages that reach a listening page in this block become kicks */
static void arrivals(g8_master *m, uint32_t n)
{
    g8_master_patch *mp = m->mp;
    float sps = G8_RIPPLE_SPEED * mp->tempo / (60.0f * m->sr);
    float refr = G8_REFRACTORY_BEATS * 60.0f / mp->tempo * m->sr;
    int i, q;
    for (i = 0; i < G8_MASTER_RIPPLES; i++) {
        g8_ripple *r = &m->rip[i];
        if (!g8_ripple_travels(r, m->sample, sps))
            continue;
        for (q = 0; q < G8_PAGES; q++) {
            const g8_slot *s = &mp->slot[q];
            uint32_t at;
            float d, vel;
            if (s->mode != G8_SLOT_LISTEN || !g8_ripple_reaches(r, q, s->x, s->y, m->sample, n, sps, &at, &d))
                continue;
            if (m->kicked[q] && (float)(int32_t)(at - m->last_kick[q]) < refr)
                continue;
            vel = g8_ripple_vel(r, d);
            if (vel < 0.05f)
                continue;
            m->kicked[q] = 1;
            m->last_kick[q] = at;
            m->kicks[q]++;
            m->kick_vel[q] = vel;
            /* a kick's strength scales its notes, but not to nothing: a distant page still answers */
            g8_page_kick(&m->page[q], at, 0.4f + 0.6f * vel, r->chain + 1);
        }
    }
}

void g8_master_render(g8_master *m, float *l, float *r, uint32_t n)
{
    g8_master_patch *mp = m->mp;
    uint32_t k;
    int p;
    if (n > G8_BLOCK_MAX)
        n = G8_BLOCK_MAX;
    mp->tempo = g8_clampf(mp->tempo, 20.0f, 300.0f);
    arrivals(m, n);
    for (k = 0; k < n; k++)
        l[k] = r[k] = 0.0f;
    for (p = 0; p < G8_PAGES; p++) {
        g8_page *pg = &m->page[p];
        g8_patch *pp = &mp->page[p];
        const g8_slot *s = &mp->slot[p];
        pp->tempo = mp->tempo;
        pp->root = mp->root;
        pp->scale = mp->scale;
        pp->seed = mp->seed + (uint32_t)p * 7919u;   /* each page its own choices */
        if (s->mode == G8_SLOT_OFF) {
            g8_page_idle(pg, n);
            continue;
        }
        pg->listen = s->mode == G8_SLOT_LISTEN;
        pg->running = m->running;
        g8_page_mix(pg, m->l, m->r, n);
        for (k = 0; k < n; k++) {
            l[k] += m->l[k];
            r[k] += m->r[k];
        }
        if (pg->out && pg->out_chain < G8_MAX_CHAIN && s->reach > 0.0f)
            g8_ripple_start(g8_ripple_slot(m->rip, G8_MASTER_RIPPLES), s->x, s->y, pg->out_at, s->reach, pg->out_vel, p,
                            pg->out_chain);
    }
    g8_fx_run(m->work, l, r, n, m->sr, mp->tempo);
    g8_master_out(l, r, n);
    m->sample += n;
}
