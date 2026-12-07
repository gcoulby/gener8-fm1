/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* The work's queue of notes for later blocks, and the arena of fields' own state (fx.h). */
#include "fx.h"

int g8_later_push(g8_work *w, const g8_event *e, uint8_t owner, int key)
{
    if (w->nlater >= (key ? G8_LATER : G8_LATER - G8_LATER_KEYS))
        return 0;
    w->later[w->nlater] = *e;
    w->later[w->nlater].owner = owner;
    w->nlater++;
    return 1;
}

int g8_later_take(g8_work *w, uint8_t owner, uint32_t t0, float f0, float len, g8_event *out, int cap)
{
    int i, kept = 0, n = 0;
    for (i = 0; i < w->nlater; i++) {
        const g8_event *e = &w->later[i];
        if (e->owner == owner && n < cap && (float)(int32_t)(e->tick - t0) + e->tfrac - f0 < len)
            out[n++] = *e;
        else
            w->later[kept++] = *e;
    }
    w->nlater = kept;
    return n;
}

void g8_later_drop(g8_work *w, uint8_t owner)
{
    int i, kept = 0;
    for (i = 0; i < w->nlater; i++)
        if (owner && w->later[i].owner != owner)
            w->later[kept++] = w->later[i];
    w->nlater = kept;
}

void *g8_state_get(g8_work *w, uint8_t owner, uint8_t slot, uint32_t bytes, int *fresh)
{
    int need = (int)((bytes + G8_CHUNK - 1u) / G8_CHUNK), i, j, run = 0;
    uint8_t *b;
    *fresh = 0;
    if (!owner || !need)
        return 0;
    for (i = 0; i < G8_CHUNKS; i++)
        if (w->chunk_owner[i] == owner && w->chunk_slot[i] == slot)
            return w->chunk[i];
    for (i = 0; i < G8_CHUNKS; i++) {   /* the first free run long enough */
        run = w->chunk_owner[i] ? 0 : run + 1;
        if (run == need)
            break;
    }
    if (run < need)
        return 0;
    for (j = i - need + 1; j <= i; j++) {
        w->chunk_owner[j] = owner;
        w->chunk_slot[j] = slot;
    }
    b = (uint8_t *)w->chunk[i - need + 1];
    for (j = 0; j < need * G8_CHUNK; j++)
        b[j] = 0;
    *fresh = 1;
    return b;
}

void g8_state_drop(g8_work *w, uint8_t owner, int slot)
{
    int i;
    for (i = 0; i < G8_CHUNKS; i++)
        if (!owner || (w->chunk_owner[i] == owner && (slot < 0 || w->chunk_slot[i] == (uint8_t)slot)))
            w->chunk_owner[i] = 0;
}

const void *g8_state_find(const g8_work *w, uint8_t owner, uint8_t slot)
{
    int i;
    for (i = 0; owner && i < G8_CHUNKS; i++)
        if (w->chunk_owner[i] == owner && w->chunk_slot[i] == slot)
            return w->chunk[i];
    return 0;
}
