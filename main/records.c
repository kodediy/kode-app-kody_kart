/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file records.c
 * @brief records_add(): the rules. records_load/save live in records_save.c (the SDK).
 */
#include "records.h"

#include <string.h>

void records_init(records_t *r)
{
    memset(r, 0, sizeof *r);
    r->version = RECORDS_VERSION;
}

static bool better(uint32_t *best, float seconds)
{
    if ( 0.0f >= seconds )
    {
        return false;
    }
    const uint32_t cs = (uint32_t)(seconds * 100.0f + 0.5f);
    if ( *best && (cs >= *best) )
    {
        return false;
    }
    *best = cs;
    return true;
}

void records_from_v1(records_t *r, const records_v1_t *v1)
{
    records_init(r);
    r->races = v1->races;
    r->wins = v1->wins;
    r->podiums = v1->podiums;
    for ( int m = 0; REC_MODES > m; m++ )
    {
        for ( int c = 0; REC_CCS > c; c++ )
        {
            r->best_race_cs[0][m][c] = v1->best_race_cs[m][c];
            r->best_lap_cs[0][m][c] = v1->best_lap_cs[m][c];
        }
    }
}

void records_from_v2(records_t *r, const records_v2_t *v2)
{
    records_init(r);
    r->races = v2->races;
    r->wins = v2->wins;
    r->podiums = v2->podiums;
    for ( int k = 0; REC_V2_CIRCUITS > k; k++ )
    {
        for ( int m = 0; REC_MODES > m; m++ )
        {
            for ( int c = 0; REC_CCS > c; c++ )
            {
                r->best_race_cs[k][m][c] = v2->best_race_cs[k][m][c];
                r->best_lap_cs[k][m][c] = v2->best_lap_cs[k][m][c];
            }
        }
    }
}

bool records_read(records_t *r, const void *blob, size_t len)
{
    const uint16_t version = *(const uint16_t *)blob;
    if ( (sizeof(records_t) == len) && (RECORDS_VERSION == version) )
    {
        memcpy(r, blob, len);
        return true;
    }
    if ( (sizeof(records_v3_t) == len) && (3 == version) )
    {
        const records_v3_t *v3 = blob;
        records_init(r);
        r->races = v3->races;
        r->wins = v3->wins;
        r->podiums = v3->podiums;
        memcpy(r->best_race_cs, v3->best_race_cs, sizeof v3->best_race_cs);
        memcpy(r->best_lap_cs, v3->best_lap_cs, sizeof v3->best_lap_cs);
        return true;
    }
    if ( (sizeof(records_v2_t) == len) && (2 == version) )
    {
        records_from_v2(r, blob);
        return true;
    }
    if ( (sizeof(records_v1_t) == len) && (1 == version) )
    {
        records_from_v1(r, blob);
        return true;
    }
    return false;
}

uint32_t records_add(records_t *r, int circuit, int mode, int cc, float race_s, float best_lap_s, int place,
                     int racers)
{
    if ( (0 > circuit) || (REC_CIRCUITS <= circuit) || (0 > mode) || (REC_MODES <= mode) || (0 > cc) || (REC_CCS <= cc) )
    {
        return 0;
    }
    uint32_t ev = 0;
    if ( UINT16_MAX > r->races )
    {
        r->races++;
    }
    if ( (1 < racers) && (1 == place) && (UINT16_MAX > r->wins) )
    {
        r->wins++;
    }
    if ( (1 < racers) && (3 >= place) && (UINT16_MAX > r->podiums) )
    {
        r->podiums++;
    }
    if ( better(&r->best_race_cs[circuit][mode][cc], race_s) )
    {
        ev |= REC_NEW_RACE;
    }
    if ( better(&r->best_lap_cs[circuit][mode][cc], best_lap_s) )
    {
        ev |= REC_NEW_LAP;
    }
    return ev;
}
