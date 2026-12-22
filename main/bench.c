/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file bench.c
 * @brief bench.h: sums, worst, percentiles.
 */
#include "bench.h"

#include <stdlib.h>
#include <string.h>

const char *const PF_NAMES[PF_N] = {
    "upd", "sky", "gnd", "spr", "wx", "hud", "map", "misc", "wait", "up", "post", "yld",
};

void bench_reset(bench_t *b)
{
    memset(b->sum, 0, sizeof b->sum);
    memset(b->max, 0, sizeof b->max);
    b->n = 0;
    b->total_us = 0;
    memset(b->refreshes, 0, sizeof b->refreshes);
}

void bench_frame(bench_t *b, const uint32_t st[PF_N], uint32_t frame_us)
{
    for ( int i = 0; PF_N > i; i++ )
    {
        b->sum[i] += st[i];
        if ( st[i] > b->max[i] )
        {
            b->max[i] = st[i];
        }
    }
    if ( BENCH_MAX > b->n )
    {
        b->ft[b->n] = frame_us;
    }
    b->n++;
    b->total_us += frame_us;
    /* The panel refreshes at 59.4 Hz (16.8 ms): a frame takes one refresh, two, or more. */
    if ( 25200u > frame_us )
    {
        b->refreshes[0]++;
    }
    else
    {
        if ( 42000u > frame_us )
        {
            b->refreshes[1]++;
        }
        else
        {
            b->refreshes[2]++;
        }
    }
}

static int cmp_u32(const void *a, const void *b)
{
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    if ( x < y )
    {
        return -1;
    }
    else
    {
        return x > y;
    }
}

void bench_result(const bench_t *b, bench_result_t *out, uint32_t *scratch)
{
    memset(out, 0, sizeof *out);
    out->frames = b->n;
    memcpy(out->refreshes, b->refreshes, sizeof out->refreshes);
    if ( !b->n )
    {
        return;
    }
    if ( b->total_us )
    {
        out->avg_fps = (float)b->n * 1e6f / (float)(b->total_us);
    }
    else
    {
        out->avg_fps = (float)b->n * 1e6f / (float)(1);
    }
    uint32_t kept;
    if ( BENCH_MAX > b->n )
    {
        kept = b->n;
    }
    else
    {
        kept = BENCH_MAX;
    }
    memcpy(scratch, b->ft, kept * sizeof(uint32_t));
    qsort(scratch, kept, sizeof(uint32_t), cmp_u32);
    uint32_t p99;
    if ( (kept * 99u) / 100u < kept )
    {
        p99 = scratch[((kept * 99u) / 100u)];
    }
    else
    {
        p99 = scratch[(kept - 1u)];
    }
    if ( p99 )
    {
        out->p1_fps = 1e6f / (float)p99;
    }
    else
    {
        out->p1_fps = 0.0f;
    }
    if ( scratch[kept - 1u] )
    {
        out->min_fps = 1e6f / (float)scratch[kept - 1u];
    }
    else
    {
        out->min_fps = 0.0f;
    }
    for ( int i = 0; PF_N > i; i++ )
    {
        out->ms[i] = (float)b->sum[i] / (float)b->n / 1000.0f;
        out->max_ms[i] = (float)b->max[i] / 1000.0f;
    }
}
