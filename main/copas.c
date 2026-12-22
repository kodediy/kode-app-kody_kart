/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file copas.c
 * @brief The cups (copas.h): a name and its circuits, as TK_ALL indices.
 *
 * Easiest first, and each cup a mix of looks. The first three circuits ever
 * made open the first two cups; each cup ends on the circuit it is named for.
 */
#include "copas.h"

#include <stddef.h>

/* A circuit moves by moving its number, a cup grows by adding one, a new cup is a new line (and its badge in
 * screens_badge(), and its cell on the hub). Whatever the split, every circuit is in one cup: test_circuits checks. */
#define RACES(...) .n = sizeof((const signed char[]){ __VA_ARGS__ }), .race = { __VA_ARGS__ }
static const struct {
    const char *name;
    unsigned char n;
    signed char race[COPA_MAX];   /* TK_ALL indices, in the Grand Prix's order */
} CUPS[] = {
    { "ACORN CUP",     RACES(0, 1, 27, 4, 5, 29, 6, 3) },        /* wide, forgiving: learn to drift  */
    { "SUNFLOWER CUP", RACES(8, 2, 25, 9, 11, 31, 10, 7) },      /* hairpins, ice, square corners    */
    { "COMET CUP",     RACES(13, 15, 26, 12, 17, 28, 14, 16) },  /* narrower, tighter, sand bites    */
    { "KODE CUP",      RACES(18, 19, 24, 20, 21, 30, 22, 23) },   /* the narrowest roads, every trick */
};

#define N_CUPS ((int)(sizeof CUPS / sizeof CUPS[0]))

int copa_count(void)
{
    return N_CUPS;
}

int copa_len(int c)
{
    if ( (0 <= c) && (N_CUPS > c) )
    {
        return CUPS[c].n;
    }
    else
    {
        return 0;
    }
}

const char *copa_name(int c)
{
    if ( (0 <= c) && (N_CUPS > c) )
    {
        return CUPS[c].name;
    }
    else
    {
        return NULL;
    }
}

int copa_circuit(int c, int i)
{
    if ( (0 > c) || (N_CUPS <= c) || (0 > i) || (CUPS[c].n <= i) )
    {
        return -1;
    }
    return CUPS[c].race[i];
}

int copa_total(void)
{
    int n = 0;
    for ( int c = 0; N_CUPS > c; c++ )
    {
        n += CUPS[c].n;
    }
    return n;
}

int copa_nth(int n)
{
    int at = n - 1;
    for ( int c = 0; (N_CUPS > c) && (0 <= at); c++ )
    {
        if ( CUPS[c].n > at )
        {
            return CUPS[c].race[at];
        }
        at -= CUPS[c].n;
    }
    return -1;
}

bool copa_of(int circuit, int *c, int *i)
{
    for ( int k = 0; N_CUPS > k; k++ )
    {
        for ( int j = 0; CUPS[k].n > j; j++ )
        {
            if ( CUPS[k].race[j] == circuit )
            {
                if ( c )
                {
                    *c = k;
                }
                if ( i )
                {
                    *i = j;
                }
                return true;
            }
        }
    }
    return false;
}
