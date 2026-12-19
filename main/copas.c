/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file copas.c
 * @brief The cups (copas.h): a name and six TK_ALL indices each.
 *
 * Easiest first, and each cup a mix of looks. The first three circuits ever
 * made open the first two cups; each cup ends on the circuit it is named for.
 */
#include "copas.h"

#include <stddef.h>

static const struct {
    const char *name;
    signed char race[COPA_CIRCUITS];   /* TK_ALL indices, in the Grand Prix's order */
} CUPS[] = {
    {
        "ACORN CUP",     { 0, 1, 4, 5, 6, 3 }
    }
    ,        /* wide, forgiving: learn to drift  */
    {
        "SUNFLOWER CUP", { 8, 2, 9, 11, 10, 7 }
    }
    ,      /* hairpins, ice, square corners    */
    {
        "COMET CUP",     { 13, 15, 12, 17, 14, 16 }
    }
    ,  /* narrower, tighter, sand bites    */
    {
        "KODE CUP",      { 18, 19, 20, 21, 22, 23 }
    }
    ,  /* the narrowest roads, every trick */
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
        return COPA_CIRCUITS;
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
    if ( (0 > c) || (N_CUPS <= c) || (0 > i) || (COPA_CIRCUITS <= i) )
    {
        return -1;
    }
    return CUPS[c].race[i];
}

bool copa_of(int circuit, int *c, int *i)
{
    for ( int k = 0; N_CUPS > k; k++ )
    {
        for ( int j = 0; COPA_CIRCUITS > j; j++ )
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
