/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Systems that unfold by rule: change ringing (bells), an L-system's
 * self-similar melody, and Wolfram's elementary automata. As Gener8's
 * src/core/fields/systems.ts (MIT, Copyright (c) 2026 Graham Coulby). */
#include "field.h"
#include "visuals.h"
#include "rand.h"

/* ---------------------------------------------------------------- bells --- */
/* Change ringing: the sounds inside are bells, numbered clockwise from the top. Each change rings every bell once in
 * some order; the method decides how the order moves on, swapping neighbours so the bells weave through every
 * place. Pairs of changes are a whole pull, with a gap before each handstroke as in a tower. */

#define MAX_BELLS 12
static const char *const METHODS[4] = {"ROUNDS", "PLAIN HUNT", "PLAIN BOB", "SHUFFLE"};
static const uint8_t BELL_RATES[4] = {2, 3, 4, 6};

typedef struct {
    uint8_t n, method;           /* n 0: not started */
    uint8_t row[MAX_BELLS];      /* the bell at each place, for change `at` */
    uint32_t at;
} bell_state;

static void method_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, METHODS[g8_pick(h[0], 4)]);
}

static void bell_rate_text(const float *h, char *b)
{
    g8_text_uint(BELL_RATES[g8_pick(h[1], 4)], b);
    g8_text_cat(b, "/BEAT");
}

/* swaps neighbouring pairs from place `from` on: 0 is a cross, 1 keeps the lead, 2 the first two */
static void swap_from(uint8_t *row, int n, int from)
{
    int i;
    for (i = from; i + 1 < n; i += 2) {
        uint8_t t = row[i];
        row[i] = row[i + 1];
        row[i + 1] = t;
    }
}

static void change(const g8_field_ctx *c, bell_state *st, uint32_t ch)
{
    int n = st->n, i;
    if (st->method == 1)
        swap_from(st->row, n, (int)(ch % 2u));
    else if (st->method == 2)
        swap_from(st->row, n, ch % (uint32_t)(2 * n) == (uint32_t)(2 * n - 1) ? 2 : (int)(ch % 2u));
    else if (st->method == 3)
        for (i = 0; i + 1 < n; i++) {
            uint8_t t;
            if (g8_rand01(c->seed, c->id, 21u, ch * 16u + (uint32_t)i) < 0.5f)
                continue;
            t = st->row[i];
            st->row[i] = st->row[i + 1];
            st->row[i + 1] = t;
            i++;
        }
}

static void rounds(bell_state *st)
{
    int i;
    for (i = 0; i < MAX_BELLS; i++)
        st->row[i] = (uint8_t)i;
    st->at = 0;
}

/* the row for change r, moving on from the one kept (or from rounds when going back). A field that starts far into
 * a long run starts from rounds there, rather than ring every change before it in one block. */
static const uint8_t *row_at(const g8_field_ctx *c, bell_state *st, uint32_t r)
{
    if (r < st->at)
        rounds(st);
    if (r - st->at > 64u) {
        rounds(st);
        st->at = r;
    }
    while (st->at < r)
        change(c, st, st->at++);
    return st->row;
}

static void bells_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    bell_state *st = (bell_state *)c->big;
    int n = nm < MAX_BELLS ? nm : MAX_BELLS, method = g8_pick(c->h[0], 4), order[MAX_BELLS], i, j;
    uint32_t step = G8_PPQ / BELL_RATES[g8_pick(c->h[1], 4)], pull = 2u * (uint32_t)n + 1u, s;
    if (st->n != n || st->method != method) {
        st->n = (uint8_t)n;
        st->method = (uint8_t)method;
        rounds(st);
    }
    for (i = 0; i < n; i++) {   /* the bells clockwise from the top */
        for (j = i; j > 0 && m[order[j - 1]].angle > m[i].angle; j--)
            order[j] = order[j - 1];
        order[j] = i;
    }
    for (s = g8_grid_first(c, step); g8_in_block(c, s * step); s++) {
        uint32_t k = s % pull, r;
        const g8_member *b;
        if (k == 0u)
            continue;   /* the handstroke gap */
        r = s / pull * 2u + (k - 1u >= (uint32_t)n ? 1u : 0u);
        b = &m[order[row_at(c, st, r)[(k - 1u) % (uint32_t)n]]];
        g8_emit(c, b->sound, s * step, 0, (0.4f + 0.5f * b->depth) * (r % 2u ? 0.9f : 1.0f), step * 3u / 2u);
    }
}

const g8_field_type g8_field_bells = {
    .name = "BELLS", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 360.0f, .h = 360.0f,
    .nhandles = 2, .handle = {{"METHOD", 0.67f, method_text}, {"RATE", 0.67f, bell_rate_text}},
    .schedule = bells_schedule, .state = sizeof(bell_state),
};

/* -------------------------------------------------------------- lsystem --- */
/* A short rule rewritten into itself generation after generation grows a long, self-similar melody (or, for
 * cantor, a rhythm). Every sound inside plays it in 8ths from its own note, starting where its angle points, so
 * sounds round the circle are staggered copies. Symbols: A and F play and step up a degree, B plays and steps down,
 * X is a rest, + and - move without playing, [ and ] keep and bring back the degree.
 *
 * The melody is not kept: it is unfolded from the rule each time a step needs it, depth first, as far as the notes
 * wanted, so it costs no memory. The field keeps only its length, in its first member value. */

#define LSYS_MAX 512
#define LSYS_GROWN 2048   /* no generation is grown from a string this long */
#define LSYS_REST 127

typedef struct {
    const char *label;
    char axiom;
    const char *rule[5];   /* for A, B, X, F, Y */
} grammar;

static const grammar GRAMMARS[4] = {
    {"ALGAE", 'A', {"AB", "A", 0, 0, 0}},
    {"CANTOR", 'A', {"AXA", 0, "XXX", 0, 0}},
    {"KOCH", 'F', {0, 0, 0, "F+F-F-F+F", 0}},
    {"TREE", 'Y', {0, 0, "", "FX", "F[+Y][-Y]FY"}},
};

static int sym_index(char s)
{
    switch (s) {
    case 'A': return 0;
    case 'B': return 1;
    case 'X': return 2;
    case 'F': return 3;
    case 'Y': return 4;
    }
    return -1;
}

static const char *rule_of(const grammar *g, char s)
{
    int k = sym_index(s);
    const char *r = k < 0 ? 0 : g->rule[k];
    return r && *r ? r : 0;
}

static int lsys_rule(const float *h) { return g8_pick(h[0], 4); }
static int lsys_gens(const float *h) { return 1 + g8_round(h[1] * 5.0f); }

static void rule_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, GRAMMARS[lsys_rule(h)].label);
}

static void gens_text(const float *h, char *b)
{
    g8_text_uint((uint32_t)lsys_gens(h), b);
    g8_text_cat(b, " GENS");
}

/* the generations the string is grown through: g, unless it grows past LSYS_GROWN first (counted, not written) */
static int grown_gens(const grammar *gr, int g)
{
    uint32_t n[6] = {0}, next[6], len = 1;   /* how many of A B X F Y, and of everything else */
    int i, k;
    n[sym_index(gr->axiom)] = 1;
    for (i = 0; i < g && len < LSYS_GROWN; i++) {
        for (k = 0; k < 6; k++)
            next[k] = k < 5 && rule_of(gr, "ABXFY"[k]) ? 0u : n[k];
        for (k = 0; k < 5; k++) {
            const char *r = rule_of(gr, "ABXFY"[k]);
            for (; r && *r; r++) {
                int j = sym_index(*r);
                next[j < 0 ? 5 : j] += n[k];
            }
        }
        for (len = 0, k = 0; k < 6; k++)
            len += n[k] = next[k];
    }
    return i;
}

typedef struct {
    const grammar *gr;
    int deg, sp, n;           /* n: notes and rests so far */
    int8_t stack[16];
    int nq;                   /* the places wanted, and what is found there */
    const int *want;
    int8_t *got;
    int last;                 /* the furthest place wanted */
} walk;

static void move(walk *w, int d)
{
    w->deg += d;
    if (w->deg > 7)
        w->deg = 14 - w->deg;
    if (w->deg < -7)
        w->deg = -14 - w->deg;
}

static int out(walk *w, int v)
{
    int i;
    for (i = 0; i < w->nq; i++)
        if (w->want[i] == w->n)
            w->got[i] = (int8_t)v;
    w->n++;
    return w->n < LSYS_MAX && w->n <= w->last;
}

static int symbol(walk *w, char s)
{
    switch (s) {
    case 'A':
    case 'F':
        if (!out(w, w->deg))
            return 0;
        move(w, 1);
        break;
    case 'B':
        if (!out(w, w->deg))
            return 0;
        move(w, -1);
        break;
    case 'X':
        return out(w, LSYS_REST);
    case '+':
        move(w, 1);
        break;
    case '-':
        move(w, -1);
        break;
    case '[':
        if (w->sp < 16)
            w->stack[w->sp++] = (int8_t)w->deg;
        break;
    case ']':
        w->deg = w->sp ? w->stack[--w->sp] : 0;
        break;
    }
    return 1;
}

static int expand(walk *w, char s, int gen)
{
    const char *r = gen > 0 ? rule_of(w->gr, s) : 0;
    if (!r)
        return symbol(w, s);
    for (; *r; r++)
        if (!expand(w, *r, gen - 1))
            return 0;
    return 1;
}

/* unfolds the melody far enough to find the places wanted (or, with none, to its end): its length so far */
static int unfold(const grammar *gr, int gens, const int *want, int8_t *got, int nq)
{
    walk w;
    int i;
    w.gr = gr;
    w.deg = w.sp = w.n = 0;
    w.nq = nq;
    w.want = want;
    w.got = got;
    w.last = nq ? 0 : LSYS_MAX;
    for (i = 0; i < nq; i++)
        if (want[i] > w.last)
            w.last = want[i];
    expand(&w, gr->axiom, gens);
    return w.n;
}

static void lsys_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    const uint32_t step = G8_PPQ / 2u;
    int rule = lsys_rule(c->h), gens = lsys_gens(c->h), n, i, want[16];
    const grammar *gr = &GRAMMARS[rule];
    int32_t key = 0x40000000 | (rule << 24) | (gens << 16);
    int8_t got[16];
    uint32_t s;
    if ((c->state[0] & 0x7fff0000) != key)   /* new rules: measure the melody */
        c->state[0] = key | unfold(gr, grown_gens(gr, gens), 0, 0, 0);
    n = c->state[0] & 0xffff;
    if (nm > 16)
        nm = 16;
    for (s = g8_grid_first(c, step); g8_in_block(c, s * step); s++) {
        if (!n) {   /* nothing grew: a single note */
            for (i = 0; i < nm; i++)
                g8_emit(c, m[i].sound, s * step, 0, 0.4f + 0.5f * m[i].depth, step * 9u / 10u);
            continue;
        }
        for (i = 0; i < nm; i++) {
            want[i] = (int)((s + (uint32_t)g8_round(m[i].angle * (float)n)) % (uint32_t)n);
            got[i] = LSYS_REST;
        }
        unfold(gr, grown_gens(gr, gens), want, got, nm);
        for (i = 0; i < nm; i++)
            if (got[i] != LSYS_REST)
                g8_emit(c, m[i].sound, s * step, got[i], 0.4f + 0.5f * m[i].depth, step * 9u / 10u);
    }
}

const g8_field_type g8_field_lsystem = {
    .name = "L-SYSTEM", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_CIRCLE, .w = 340.0f, .h = 340.0f,
    .nhandles = 2, .handle = {{"RULE", 0.0f, rule_text}, {"GENS", 0.5f, gens_text}},
    .schedule = lsys_schedule,
};

/* ------------------------------------------------------------ automaton --- */
/* Wolfram's elementary automata: a row of cells, each generation worked out from the one before by the rule (each
 * cell's next state from itself and its two neighbours). Rule 30 is chaotic, 90 a Sierpinski triangle, 110 a
 * crawling texture. A sound plays when its column is lit in the new row. A row that dies out (or fills up) is
 * seeded again. The field keeps its recent rows, newest last, for drawing. */

#define AUTO_CELL 24.0f
#define AUTO_COLS 32
#define AUTO_ROWS 12
static const uint8_t AUTO_RULES[7] = {30, 90, 110, 150, 184, 54, 45};
static const uint8_t AUTO_RATES[3] = {1, 2, 4};

typedef struct {
    uint8_t cols, rows;           /* 0: not started */
    uint32_t hist[AUTO_ROWS];     /* a bit a column */
} auto_state;

static void auto_rule_text(const float *h, char *b)
{
    b[0] = 0;
    g8_text_cat(b, "RULE ");
    g8_text_uint(AUTO_RULES[g8_pick(h[0], 7)], b + 5);
}

static void auto_rate_text(const float *h, char *b)
{
    g8_text_uint(AUTO_RATES[g8_pick(h[1], 3)], b);
    g8_text_cat(b, " ROWS/BEAT");
}

static uint32_t auto_seed(const g8_field_ctx *c, int cols, int32_t g)
{
    uint32_t row = 0;
    int k;
    if (g < 0)
        return 1u << (cols >> 1);
    for (k = 0; k < cols; k++)
        if (g8_rand01(c->seed, c->id, 23u, (uint32_t)g * 64u + (uint32_t)k) < 0.3f)
            row |= 1u << k;
    return row;
}

static void auto_schedule(const g8_field_ctx *c, const g8_member *m, int nm)
{
    auto_state *st = (auto_state *)c->big;
    int cols = (int)(c->bw / AUTO_CELL), rows = (int)(c->bh / AUTO_CELL), rule = AUTO_RULES[g8_pick(c->h[0], 7)], i, k;
    uint32_t gen_t = G8_PPQ / AUTO_RATES[g8_pick(c->h[1], 3)], g, all;
    cols = cols < 3 ? 3 : cols > AUTO_COLS ? AUTO_COLS : cols;
    rows = rows < 2 ? 2 : rows > AUTO_ROWS ? AUTO_ROWS : rows;
    all = cols == 32 ? 0xffffffffu : (1u << cols) - 1u;
    if (st->cols != cols || st->rows != rows) {
        for (k = 0; k < AUTO_ROWS; k++)
            st->hist[k] = 0;
        st->cols = (uint8_t)cols;
        st->rows = (uint8_t)rows;
        st->hist[rows - 1] = auto_seed(c, cols, -1);
    }
    for (g = g8_grid_first(c, gen_t); g8_in_block(c, g * gen_t); g++) {
        uint32_t prev = st->hist[rows - 1], row = 0;
        for (k = 0; k + 1 < rows; k++)
            st->hist[k] = st->hist[k + 1];
        for (k = 0; k < cols; k++) {
            uint32_t l = (prev >> ((k - 1 + cols) % cols)) & 1u, me = (prev >> k) & 1u, r = (prev >> ((k + 1) % cols)) & 1u;
            row |= (((uint32_t)rule >> ((l << 2) | (me << 1) | r)) & 1u) << k;
        }
        if (row == 0u || row == all)
            row = auto_seed(c, cols, (int32_t)g);
        st->hist[rows - 1] = row;
        for (i = 0; i < nm; i++) {
            int col = (int)((m[i].lx / c->w + 0.5f) * (float)cols);
            col = col < 0 ? 0 : col >= cols ? cols - 1 : col;
            if ((row >> col) & 1u)
                g8_emit(c, m[i].sound, g * gen_t, 0, 0.4f + 0.6f * m[i].depth, gen_t * 9u / 10u);
        }
    }
}

const g8_field_type g8_field_automaton = {
    .name = "AUTOMATON", .role = G8_ROLE_GENERATOR, .shape = G8_SHAPE_RECT, .w = 288.0f, .h = 168.0f,
    .nhandles = 2, .handle = {{"RULE", 0.0f, auto_rule_text}, {"RATE", 0.5f, auto_rate_text}},
    .schedule = auto_schedule, .state = sizeof(auto_state),
};

/* The recent rows, for drawing them: columns, rows, a row each, oldest first; 0 if not started */
int g8_automaton_rows(const void *big, int *cols, const uint32_t **rows)
{
    const auto_state *st = (const auto_state *)big;
    if (!st || !st->cols)
        return 0;
    *cols = st->cols;
    *rows = st->hist;
    return st->rows;
}
