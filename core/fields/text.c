/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Graham Coulby */
/* Text for the fields' handle values */
#include "field.h"

void g8_text_uint(uint32_t u, char *b)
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

void g8_text_fixed(float v, int dec, char *b)
{
    static const uint32_t SCALE[] = {1u, 10u, 100u, 1000u};
    uint32_t s = SCALE[dec < 0 ? 0 : dec > 3 ? 3 : dec], x;
    int k;
    if (v < 0.0f) {
        *b++ = '-';
        v = -v;
    }
    x = (uint32_t)(v * (float)s + 0.5f);
    g8_text_uint(x / s, b);
    if (s == 1u)
        return;
    while (*b)
        b++;
    *b++ = '.';
    for (k = (int)(s == 10u ? 1 : s == 100u ? 2 : 3) - 1; k >= 0; k--)
        b[k] = (char)('0' + x % 10u), x /= 10u;
    b[s == 10u ? 1 : s == 100u ? 2 : 3] = 0;
}

void g8_text_cat(char *b, const char *s)
{
    while (*b)
        b++;
    while (*s)
        *b++ = *s++;
    *b = 0;
}

void g8_text_int(int32_t v, char *b)
{
    if (v < 0) {
        *b++ = '-';
        v = -v;
    } else if (v > 0) {
        *b++ = '+';
    }
    g8_text_uint((uint32_t)v, b);
}
