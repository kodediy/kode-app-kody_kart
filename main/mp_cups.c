/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file mp_cups.c
 * @brief Multiplayer's door to the cups: copas.c's table.
 *
 * The lobby and the network only ever say (cup index, circuit index); this file turns those into circuits.
 */
#include "mp_cups.h"

#include "copas.h"

int mp_cup_count(void)
{
    if ( copa_count() > 0 )
    {
        return copa_count();
    }
    else
    {
        return 1;
    }
}

int mp_cup_len(int cup)
{
    const int n = copa_len(cup);
    if ( 0 < n )
    {
        return n;
    }
    else
    {
        return 1;
    }
}

int mp_cup_circuit(int cup, int i)
{
    const int n = mp_cup_len(cup);
    const int c = copa_circuit(cup, ((i % n) + n) % n);
    if ( 0 <= c )
    {
        return c;
    }
    else
    {
        return 0;
    }
}

const char *mp_cup_name(int cup)
{
    const char *n = copa_name(cup);
    if ( n )
    {
        return n;
    }
    else
    {
        return "CUP";
    }
}

int mp_circuit_count(void)
{
    return TK_CIRCUITS;
}

const tk_def_t *mp_circuit(int i)
{
    const int n = mp_circuit_count();
    return TK_ALL[((i % n) + n) % n];
}
