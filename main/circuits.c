/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file circuits.c
 * @brief The circuits, as data (track.h tk_def_t).
 */
#include "track.h"

/* Kody Circuit, driven anticlockwise on the map: the start straight along the
 * bottom heading east, up the right side, west along the top with a dip into
 * the infield, and down the left side back to the line. */
static const tk_pt_t KODY_PTS[] = {
    {
        300, 880
    }
    , {560, 880}, {760, 875},             /* the start straight            */
    {
        900, 820
    }
    , {930, 690},                          /* T1: a long left sweeper       */
    {
        880, 580
    }
    , {920, 470}, {900, 340},              /* the S up the right side       */
    {
        850, 230
    }
    , {760, 180}, {650, 200},              /* T3: the top-right hairpin     */
    {
        580, 300
    }
    , {560, 430}, {480, 500}, {420, 430},  /* the dip: down, round, up      */
    {
        420, 300
    }
    , {360, 180}, {240, 140},              /* out of the dip, the top-left  */
    {
        130, 230
    }
    , {110, 380}, {160, 520}, {120, 660},  /* down the left side            */
    {
        150, 800
    }
    , {220, 870},                          /* the last bend onto the line   */
};

/* Where the fun is (s = texels from the line, see host/track_preview.c):
 * sand outside the two fast left-handers punishes a wide line; a pad on the
 * straight rewards the inside; the pad out of the dip rewards a clean
 * hairpin; the shortcut over the dip's sand only pays with a turbo. */
static const tk_feature_t KODY_FEATURES[] = {
    {
        TK_F_SAND,  600,  790,  22,  36
    }
    ,  /* outside T1                 */
    {
        TK_F_SAND, 2280, 2470,  22,  36
    }
    ,  /* outside the top-left       */
    {
        TK_F_SAND, 1790, 1880, -36, -22
    }
    ,  /* outside the dip's hairpin  */
    {
        TK_F_BOOST, 330,  356, -18,  -4
    }
    ,  /* the straight, on the left... */
    {
        TK_F_RAMP,  226,  254,   0,  16
    }
    ,  /* ...or the ramp on the right */
    {
        TK_F_RAMP, 1022, 1050, -16,   0
    }
    ,  /* the right side's straight  */
    {
        TK_F_BOOST,1985, 2010,  -8,   8
    }
    ,  /* out of the dip             */
    {
        TK_F_BOOST,2860, 2885,   4,  18
    }
    ,  /* the left side's kink       */
    {
        TK_F_ITEMS, 180,  181, -16,  16
    }
    ,  /* item boxes: the straight   */
    {
        TK_F_ITEMS,1530, 1531, -16,  16
    }
    ,  /*   the top, before the dip  */
    {
        TK_F_ITEMS,2700, 2701, -16,  16
    }
    ,  /*   down the left side       */
    {
        TK_F_SEEDS, 470,  550,  12,  12
    }
    ,  /* seed rows: a lane each     */
    {
        TK_F_SEEDS,1020, 1100,  10,  10
    }
    ,
    {
        TK_F_SEEDS,2090, 2170,   0,   0
    }
    ,
    {
        TK_F_SEEDS,2560, 2640,   8,   8
    }
    ,
    {
        TK_F_SEEDS,3000, 3080,  -8,  -8
    }
    ,
};

/* Straight across the bottom of the dip, through both walls. */
static const tk_pt_t KODY_CUT[] = { {556, 405}, {490, 412}, {426, 405} };

const tk_def_t TK_KODY_CIRCUIT = {
    .name = "KODY CIRCUIT",
    .pts = KODY_PTS,
    .n_pts = sizeof KODY_PTS / sizeof KODY_PTS[0],
    .half_w = 22,
    .verge = 14,
    .features = KODY_FEATURES,
    .n_features = sizeof KODY_FEATURES / sizeof KODY_FEATURES[0],
    .cut = KODY_CUT,
    .n_cut = sizeof KODY_CUT / sizeof KODY_CUT[0],
    .lake = {520, 700},
    .lake_r = {250, 85},
    .laps = 3,
    .rules = 1,
};

/* Kody Beach, driven clockwise: a fast run along the top, a long right-hander
 * down to a chicane, a hairpin by the sea, a twisty climb back through the
 * dunes. The verge is sand all round; outside the walls, the sea. */
static const tk_pt_t BEACH_PTS[] = {
    {
        220, 190
    }
    , {480, 170}, {760, 190},              /* the start straight        */
    {
        890, 290
    }
    , {900, 440},                          /* the long right-hander     */
    {
        770, 520
    }
    , {860, 620},                          /* the chicane               */
    {
        900, 780
    }
    , {820, 890}, {690, 870},              /* the hairpin by the sea    */
    {
        620, 760
    }
    , {500, 720}, {420, 820},              /* the dune wiggle           */
    {
        290, 870
    }
    , {160, 800},                          /* the bottom-left bend      */
    {
        130, 640
    }
    , {265, 530}, {150, 410},              /* the climb: an S           */
    {
        130, 280
    }
    ,                                      /* the last bend onto the line */
};

static const tk_feature_t BEACH_FEATURES[] = {
    {
        TK_F_BOOST, 240,  266,  -6,   8
    }
    ,   /* the straight                */
    {
        TK_F_BOOST,1700, 1725,  -8,   8
    }
    ,   /* out of the dune wiggle      */
    {
        TK_F_ITEMS, 150,  151, -16,  16
    }
    ,
    {
        TK_F_ITEMS,1080, 1081, -16,  16
    }
    ,
    {
        TK_F_ITEMS,2250, 2251, -16,  16
    }
    ,
    {
        TK_F_SEEDS, 400,  480,  -8,  -8
    }
    ,
    {
        TK_F_SEEDS, 900,  980,   8,   8
    }
    ,
    {
        TK_F_SEEDS,1500, 1580,   0,   0
    }
    ,
    {
        TK_F_SEEDS,2500, 2580, -10, -10
    }
    ,
};

/* Across the foot of the dune: deep sand, worth it with a turbo. */
static const tk_pt_t BEACH_CUT[] = { {616, 772}, {540, 790}, {458, 784} };

const tk_def_t TK_KODY_BEACH = {
    .name = "KODY BEACH",
    .pts = BEACH_PTS,
    .n_pts = sizeof BEACH_PTS / sizeof BEACH_PTS[0],
    .half_w = 21,
    .verge = 16,
    .features = BEACH_FEATURES,
    .n_features = sizeof BEACH_FEATURES / sizeof BEACH_FEATURES[0],
    .cut = BEACH_CUT,
    .n_cut = sizeof BEACH_CUT / sizeof BEACH_CUT[0],
    .laps = 3,
    .theme = TK_THEME_BEACH,
};

/* Kody Snow, anticlockwise: out of the line up the right side, a long icy
 * sweeper, a hairpin at the top, down through the middle over the frozen
 * stretch, a hairpin round the snowbank, up and round the top-left, and down
 * the left side home. Ice is grip-less: lift off before it, or hop across. */
static const tk_pt_t SNOW_PTS[] = {
    {
        500, 860
    }
    , {760, 860},                          /* the start straight         */
    {
        900, 780
    }
    , {920, 620},                          /* up the right side          */
    {
        860, 470
    }
    , {900, 330},                          /* the icy sweeper            */
    {
        840, 190
    }
    , {700, 150}, {620, 230},              /* the top hairpin            */
    {
        640, 380
    }
    , {560, 500},                          /* down the middle: the ice   */
    {
        420, 520
    }
    , {330, 430},                          /* round the snowbank         */
    {
        300, 280
    }
    , {200, 160}, {110, 260},              /* up and round the top-left  */
    {
        130, 420
    }
    , {220, 560}, {140, 700},              /* down the left side         */
    {
        220, 840
    }
    , {360, 880},                          /* home                       */
};

static const tk_feature_t SNOW_FEATURES[] = {
    {
        TK_F_ICE,    820, 1000, -21,  21
    }
    ,  /* the icy sweeper             */
    {
        TK_F_ICE,   1500, 1640, -21,  21
    }
    ,  /* the frozen descent          */
    {
        TK_F_BOOST,  300,  326,  -8,   8
    }
    ,
    {
        TK_F_BOOST, 2600, 2626,   4,  18
    }
    ,
    {
        TK_F_SAND,  1180, 1330,  22,  38
    }
    ,  /* deep snow outside the top hairpin */
    {
        TK_F_ITEMS,  150,  151, -16,  16
    }
    ,
    {
        TK_F_ITEMS, 1100, 1101, -16,  16
    }
    ,
    {
        TK_F_ITEMS, 2200, 2201, -16,  16
    }
    ,
    {
        TK_F_SEEDS,  420,  500,   8,   8
    }
    ,
    {
        TK_F_SEEDS, 1700, 1780,   0,   0
    }
    ,
    {
        TK_F_SEEDS, 2400, 2480,  -8,  -8
    }
    ,
};

const tk_def_t TK_KODY_SNOW = {
    .name = "KODY SNOW",
    .pts = SNOW_PTS,
    .n_pts = sizeof SNOW_PTS / sizeof SNOW_PTS[0],
    .half_w = 21,
    .verge = 15,
    .features = SNOW_FEATURES,
    .n_features = sizeof SNOW_FEATURES / sizeof SNOW_FEATURES[0],
    .laps = 3,
    .theme = TK_THEME_SNOW,
    .lake = {520, 700},
    .lake_r = {150, 70},
};

/* ------------------------------------------------------------------------
 * The cups' circuits (2026-12-18). Each cup narrows the road (half_w 24, 22,
 * 20, 18) and allows a tighter bend (host/test_circuits.c); every one has
 * rows of boxes on fair stretches, seed rows, a pad, sand or leaves outside
 * the fast bends, some a sand cut. Features count texels from the line.
 * ------------------------------------------------------------------------ */

/* Acorn Woods, clockwise round an acorn: along the cap's top (a hop over its
 * stalk), down under the cap's rim - a little S each side - and round the nut
 * to its tip. Leaves drift outside the rims and the tip. */
static const tk_pt_t ACORN_PTS[] = {
    {
        330, 170
    }
    , {480, 170}, {570, 160}, {660, 128}, {750, 160}, {840, 195},
    {
        880, 260
    }
    , {870, 330}, {800, 380}, {800, 500}, {760, 640}, {680, 780},
    {
        600, 865
    }
    , {515, 890}, {430, 865}, {350, 780}, {270, 640}, {230, 500},
    {
        230, 380
    }
    , {160, 330}, {140, 250}, {180, 180}, {240, 170},
};
static const tk_feature_t ACORN_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1150, 1151, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1971, 1972, -18, 18
    }
    ,
    {
        TK_F_SEEDS, 420, 500, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 950, 1030, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1560, 1640, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2300, 2380, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1506, 1531, -8, 8
    }
    ,
    {
        TK_F_SAND, 509, 707, -40, -24
    }
    ,
    {
        TK_F_SAND, 2101, 2249, -40, -24
    }
    ,
    {
        TK_F_SAND, 731, 798, 24, 40
    }
    ,
    {
        TK_F_SAND, 2011, 2077, 24, 40
    }
    ,
};
const tk_def_t TK_ACORN = {
    .name = "ACORN WOODS", .pts = ACORN_PTS, .n_pts = sizeof ACORN_PTS / sizeof ACORN_PTS[0],
    .half_w = 24, .verge = 16,
    .features = ACORN_FEATURES, .n_features = sizeof ACORN_FEATURES / sizeof ACORN_FEATURES[0],
    .lake = {515, 600}, .lake_r = {130, 160},
    .laps = 3, .theme = TK_THEME_WOODS,
};

/* Seed Fields, clockwise: up the left side, a wavy run east along the top, an
 * S down the right, and the kidney's dip in the bottom - the line through it
 * decides the lap. */
static const tk_pt_t SEEDF_PTS[] = {
    {
        160, 640
    }
    , {160, 470}, {175, 320}, {240, 200}, {380, 150}, {540, 190},
    {
        700, 150
    }
    , {840, 200}, {890, 330}, {830, 450}, {880, 570}, {860, 720},
    {
        760, 830
    }
    , {620, 840}, {530, 740}, {420, 700}, {320, 790}, {220, 880},
    {
        160, 860
    }
    , {160, 770},
};
static const tk_feature_t SEEDF_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1127, 1128, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 2000, 2001, -18, 18
    }
    ,
    {
        TK_F_SEEDS, 480, 560, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 880, 960, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1500, 1580, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2250, 2330, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1521, 1546, -8, 8
    }
    ,
    {
        TK_F_BOOST, 2590, 2615, -6, 8
    }
    ,
    {
        TK_F_SAND, 2460, 2578, -40, -24
    }
    ,
    {
        TK_F_SAND, 2160, 2244, 24, 40
    }
    ,
    {
        TK_F_SAND, 1338, 1410, 24, 40
    }
    ,
};
static const tk_pt_t SEEDF_CUT[] = { {560, 800}, {460, 790}, {380, 800} };
const tk_def_t TK_SEEDF = {
    .name = "SEED FIELDS", .pts = SEEDF_PTS, .n_pts = sizeof SEEDF_PTS / sizeof SEEDF_PTS[0],
    .half_w = 24, .verge = 16,
    .features = SEEDF_FEATURES, .n_features = sizeof SEEDF_FEATURES / sizeof SEEDF_FEATURES[0],
    .cut = SEEDF_CUT, .n_cut = sizeof SEEDF_CUT / sizeof SEEDF_CUT[0],
    .lake = {520, 460}, .lake_r = {220, 120},
    .laps = 3, .theme = TK_THEME_FIELDS,
};

/* Dusty Trail, clockwise round a triangle: west along the bottom, a long
 * diagonal climb to the apex, a chicane on the way down, and a wide bend back
 * onto the line. Red sand outside every corner. */
static const tk_pt_t DUSTY_PTS[] = {
    {
        600, 870
    }
    , {430, 870}, {300, 850}, {200, 770}, {170, 650}, {230, 520},
    {
        330, 380
    }
    , {400, 260}, {470, 170}, {560, 150}, {640, 210}, {690, 330},
    {
        670, 450
    }
    , {750, 530}, {820, 620}, {890, 710}, {890, 810}, {820, 870},
    {
        730, 870
    }
    ,
};
static const tk_feature_t DUSTY_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 900, 901, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1650, 1651, -18, 18
    }
    ,
    {
        TK_F_SEEDS, 400, 480, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 760, 840, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1350, 1430, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 1900, 1980, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1355, 1380, -8, 8
    }
    ,
    {
        TK_F_SAND, 1106, 1262, -40, -24
    }
    ,
    {
        TK_F_SAND, 1991, 2072, -40, -24
    }
    ,
    {
        TK_F_SAND, 1545, 1618, 24, 40
    }
    ,
};
const tk_def_t TK_DUSTY = {
    .name = "DUSTY TRAIL", .pts = DUSTY_PTS, .n_pts = sizeof DUSTY_PTS / sizeof DUSTY_PTS[0],
    .half_w = 24, .verge = 16,
    .features = DUSTY_FEATURES, .n_features = sizeof DUSTY_FEATURES / sizeof DUSTY_FEATURES[0],
    .lake = {470, 600}, .lake_r = {100, 160},
    .laps = 3, .theme = TK_THEME_CANYON,
};

/* Firefly Loop, clockwise round a D under the lamps: up the long straight, a
 * sweeping arc with a kink in its middle, and a wide bend home. */
static const tk_pt_t FIREFLY_PTS[] = {
    {
        200, 560
    }
    , {200, 390}, {215, 250}, {290, 150}, {480, 120}, {700, 160},
    {
        860, 280
    }
    , {900, 430}, {830, 520}, {870, 640}, {850, 780}, {700, 880},
    {
        500, 900
    }
    , {330, 890}, {240, 850}, {200, 780}, {200, 690},
};
static const tk_feature_t FIREFLY_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1000, 1001, -18, 18
    }
    ,
    {
        TK_F_ITEMS, 1900, 1901, -18, 18
    }
    ,
    {
        TK_F_SEEDS, 450, 530, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 800, 880, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1500, 1580, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2150, 2230, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2050, 2075, -8, 8
    }
    ,
    {
        TK_F_SAND, 1300, 1371, 24, 40
    }
    ,
    {
        TK_F_SAND, 379, 440, -40, -24
    }
    ,
};
const tk_def_t TK_FIREFLY = {
    .name = "FIREFLY LOOP", .pts = FIREFLY_PTS, .n_pts = sizeof FIREFLY_PTS / sizeof FIREFLY_PTS[0],
    .half_w = 24, .verge = 16,
    .features = FIREFLY_FEATURES, .n_features = sizeof FIREFLY_FEATURES / sizeof FIREFLY_FEATURES[0],
    .lake = {520, 520}, .lake_r = {180, 190},
    .laps = 3, .theme = TK_THEME_NIGHT,
};

/* Sunflower Row: up the left side, then three long rows through the field
 * joined by hairpins - east, west, east - down the right side and home along
 * the bottom. A sand cut across the left hairpin. */
static const tk_pt_t SUNROW_PTS[] = {
    {
        130, 560
    }
    , {130, 390}, {150, 260}, {230, 180}, {450, 170}, {680, 180},
    {
        830, 200
    }
    , {880, 280}, {820, 360}, {600, 370}, {400, 360}, {300, 390},
    {
        270, 470
    }
    , {340, 540}, {560, 540}, {760, 545}, {870, 600}, {900, 730},
    {
        820, 850
    }
    , {600, 870}, {380, 860}, {230, 870}, {130, 800}, {130, 690},
};
static const tk_feature_t SUNROW_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 1500, 1501, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 2900, 2901, -16, 16
    }
    ,
    {
        TK_F_SEEDS, 560, 640, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1300, 1380, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 2100, 2180, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 3200, 3280, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2000, 2025, -8, 8
    }
    ,
    {
        TK_F_BOOST, 3020, 3045, -8, 8
    }
    ,
    {
        TK_F_SAND, 1715, 1958, 22, 37
    }
    ,
    {
        TK_F_SAND, 1002, 1239, -37, -22
    }
    ,
    {
        TK_F_SAND, 342, 416, -37, -22
    }
    ,
    {
        TK_F_SAND, 2727, 2798, -37, -22
    }
    ,
};
static const tk_pt_t SUNROW_CUT[] = { {330, 385}, {300, 460}, {330, 535} };
const tk_def_t TK_SUNROW = {
    .name = "SUNFLOWER ROW", .pts = SUNROW_PTS, .n_pts = sizeof SUNROW_PTS / sizeof SUNROW_PTS[0],
    .half_w = 22, .verge = 15,
    .features = SUNROW_FEATURES, .n_features = sizeof SUNROW_FEATURES / sizeof SUNROW_FEATURES[0],
    .cut = SUNROW_CUT, .n_cut = sizeof SUNROW_CUT / sizeof SUNROW_CUT[0],
    .laps = 3, .theme = TK_THEME_FIELDS,
};

/* Coral Bay, anticlockwise: down the left side, a chicane along the shore,
 * up the right, then out along a spit into the bay - a hairpin at its tip -
 * and back, a hairpin by the rocks, and west along the top. */
static const tk_pt_t CORAL_PTS[] = {
    {
        150, 450
    }
    , {150, 610}, {170, 740}, {260, 850}, {420, 880}, {560, 840},
    {
        640, 890
    }
    , {780, 870}, {880, 770}, {900, 610}, {870, 470}, {760, 440},
    {
        570, 470
    }
    , {430, 440}, {420, 330}, {560, 300}, {750, 300}, {860, 240},
    {
        830, 140
    }
    , {650, 130}, {430, 150}, {250, 140}, {150, 230}, {150, 320},
};
static const tk_feature_t CORAL_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 1300, 1301, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 2700, 2701, -16, 16
    }
    ,
    {
        TK_F_SEEDS, 520, 600, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1150, 1230, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 2200, 2280, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 3050, 3130, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2120, 2145, -8, 8
    }
    ,
    {
        TK_F_SAND, 1862, 2051, -37, -22
    }
    ,
    {
        TK_F_SAND, 2438, 2618, 22, 37
    }
    ,
    {
        TK_F_SAND, 1409, 1498, 22, 37
    }
    ,
    {
        TK_F_SAND, 722, 788, -37, -22
    }
    ,
};
static const tk_pt_t CORAL_CUT[] = { {500, 462}, {460, 380}, {500, 308} };
const tk_def_t TK_CORAL = {
    .name = "CORAL BAY", .pts = CORAL_PTS, .n_pts = sizeof CORAL_PTS / sizeof CORAL_PTS[0],
    .half_w = 22, .verge = 15,
    .features = CORAL_FEATURES, .n_features = sizeof CORAL_FEATURES / sizeof CORAL_FEATURES[0],
    .cut = CORAL_CUT, .n_cut = sizeof CORAL_CUT / sizeof CORAL_CUT[0],
    .laps = 3, .theme = TK_THEME_BEACH,
};

/* Red Mesa, anticlockwise round a stepped mesa: east along the bottom, up
 * the right side by two ledges, across the flat top, and down the left by two
 * more - every corner a square one. An oasis at the foot. */
static const tk_pt_t MESA_PTS[] = {
    {
        460, 880
    }
    , {630, 880}, {780, 880}, {870, 840}, {890, 760}, {870, 700},
    {
        800, 690
    }
    , {770, 640}, {760, 540}, {730, 485}, {660, 475}, {632, 420},
    {
        630, 280
    }
    , {600, 210}, {520, 185}, {440, 205}, {405, 275}, {400, 420},
    {
        382, 478
    }
    , {300, 488}, {273, 545}, {270, 640}, {250, 692}, {180, 702},
    {
        145, 760
    }
    , {150, 840}, {240, 880}, {330, 880},
};
static const tk_feature_t MESA_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 1311, 1312, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 2350, 2351, -16, 16
    }
    ,
    {
        TK_F_SEEDS, 480, 560, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1050, 1130, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1700, 1780, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 177, 257, 10, 10
    }
    ,
    {
        TK_F_BOOST, 1470, 1496, -19, -5
    }
    ,
    {
        TK_F_RAMP, 1474, 1492, -2, 14
    }
    ,  /* off the top: a ramp or a plate */
    {
        TK_F_RAMP, 60, 88, -16, 0
    }
    ,  /* the straight at the foot   */
    {
        TK_F_BOOST, 1010, 1036, -8, 8
    }
    ,  /* up to the top              */
    {
        TK_F_SAND, 1339, 1447, 22, 37
    }
    ,
    {
        TK_F_SAND, 617, 717, -37, -22
    }
    ,
    {
        TK_F_SAND, 372, 471, 22, 37
    }
    ,
    {
        TK_F_SAND, 1169, 1267, 22, 37
    }
    ,
};
const tk_def_t TK_MESA = {
    .name = "RED MESA", .pts = MESA_PTS, .n_pts = sizeof MESA_PTS / sizeof MESA_PTS[0],
    .half_w = 22, .verge = 15,
    .features = MESA_FEATURES, .n_features = sizeof MESA_FEATURES / sizeof MESA_FEATURES[0],
    .lake = {515, 640}, .lake_r = {90, 120},
    .laps = 3, .theme = TK_THEME_CANYON, .rules = 1,
};

/* Hazel Hollow, anticlockwise: east along the bottom, up the right in a long
 * S, then down into the hollow - a deep U from the top - and out, and down
 * the left through two esses. Leaves outside the fast ones; a cut across the
 * hollow's foot. */
static const tk_pt_t HAZEL_PTS[] = {
    {
        540, 880
    }
    , {710, 880}, {850, 830}, {900, 680}, {860, 530}, {900, 380},
    {
        860, 230
    }
    , {760, 150}, {640, 160}, {585, 280}, {575, 420}, {490, 510},
    {
        405, 420
    }
    , {395, 280}, {330, 170}, {220, 160}, {150, 270}, {220, 420},
    {
        150, 570
    }
    , {210, 720}, {200, 830}, {300, 880}, {400, 880},
};
static const tk_feature_t HAZEL_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 1121, 1122, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 2304, 2305, -16, 16
    }
    ,
    {
        TK_F_SEEDS, 450, 530, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 950, 1030, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1750, 1830, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2550, 2630, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1660, 1685, -8, 8
    }
    ,
    {
        TK_F_SAND, 1980, 2149, 22, 37
    }
    ,
    {
        TK_F_SAND, 1567, 1655, -37, -22
    }
    ,
    {
        TK_F_SAND, 1161, 1244, 22, 37
    }
    ,
    {
        TK_F_SAND, 2216, 2294, 22, 37
    }
    ,
};
static const tk_pt_t HAZEL_CUT[] = { {562, 440}, {490, 445}, {418, 440} };
const tk_def_t TK_HAZEL = {
    .name = "HAZEL HOLLOW", .pts = HAZEL_PTS, .n_pts = sizeof HAZEL_PTS / sizeof HAZEL_PTS[0],
    .half_w = 22, .verge = 15,
    .features = HAZEL_FEATURES, .n_features = sizeof HAZEL_FEATURES / sizeof HAZEL_FEATURES[0],
    .cut = HAZEL_CUT, .n_cut = sizeof HAZEL_CUT / sizeof HAZEL_CUT[0],
    .lake = {700, 560}, .lake_r = {100, 180},
    .laps = 3, .theme = TK_THEME_WOODS,
};

/* Lantern Lane, clockwise round a block of the town at night: east along the
 * top, down, west under the overhang, down the lane, a wiggle along the bottom
 * and another up the left. Square corners under the lamps. */
static const tk_pt_t LANTERN_PTS[] = {
    {
        420, 160
    }
    , {590, 160}, {740, 165}, {850, 200}, {880, 310}, {870, 420},
    {
        800, 500
    }
    , {680, 500}, {590, 520}, {540, 600}, {530, 740}, {480, 850},
    {
        380, 880
    }
    , {300, 845}, {220, 880}, {150, 810}, {140, 650}, {190, 550},
    {
        140, 450
    }
    , {150, 300}, {200, 160}, {290, 160},
};
static const tk_feature_t LANTERN_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 912, 913, -16, 16
    }
    ,
    {
        TK_F_ITEMS, 1850, 1851, -16, 16
    }
    ,
    {
        TK_F_SEEDS, 420, 500, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 850, 930, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1500, 1580, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2250, 2330, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1113, 1138, -8, 8
    }
    ,
    {
        TK_F_SAND, 1600, 1741, -37, -22
    }
    ,
    {
        TK_F_SAND, 952, 1038, 22, 37
    }
    ,
    {
        TK_F_SAND, 398, 477, -37, -22
    }
    ,
};
const tk_def_t TK_LANTERN = {
    .name = "LANTERN LANE", .pts = LANTERN_PTS, .n_pts = sizeof LANTERN_PTS / sizeof LANTERN_PTS[0],
    .half_w = 22, .verge = 15,
    .features = LANTERN_FEATURES, .n_features = sizeof LANTERN_FEATURES / sizeof LANTERN_FEATURES[0],
    .lake = {340, 360}, .lake_r = {110, 110},
    .laps = 3, .theme = TK_THEME_NIGHT,
};

/* Frost Pass, anticlockwise over two peaks: east along the valley floor, up
 * to the right summit - a hairpin - down into the col, up to the left summit
 * and down the long side home. Ice on the way down from each summit. */
static const tk_pt_t FROST_PTS[] = {
    {
        430, 880
    }
    , {600, 880}, {750, 870}, {870, 800}, {900, 650}, {870, 480},
    {
        830, 320
    }
    , {805, 200}, {750, 140}, {695, 200}, {620, 360}, {560, 480},
    {
        500, 530
    }
    , {440, 480}, {390, 360}, {340, 220}, {285, 150}, {230, 190},
    {
        200, 300
    }
    , {170, 450}, {140, 600}, {150, 740}, {210, 880}, {300, 880},
};
static const tk_feature_t FROST_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1350, 1351, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 2500, 2501, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 480, 560, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1000, 1080, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1900, 1980, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2700, 2780, -6, -6
    }
    ,
    {
        TK_F_BOOST, 328, 353, -8, 8
    }
    ,
    {
        TK_F_SAND, 2054, 2179, 20, 33
    }
    ,
    {
        TK_F_SAND, 1595, 1688, -33, -20
    }
    ,
    {
        TK_F_SAND, 1117, 1202, 20, 33
    }
    ,
    {
        TK_F_ICE, 1150, 1330, -20, 20
    }
    ,
    {
        TK_F_ICE, 2080, 2300, -20, 20
    }
    ,
};
const tk_def_t TK_FROST = {
    .name = "FROST PASS", .pts = FROST_PTS, .n_pts = sizeof FROST_PTS / sizeof FROST_PTS[0],
    .half_w = 20, .verge = 13,
    .features = FROST_FEATURES, .n_features = sizeof FROST_FEATURES / sizeof FROST_FEATURES[0],
    .lake = {500, 720}, .lake_r = {160, 70},
    .laps = 3, .theme = TK_THEME_SNOW,
};

/* Peel Pier, clockwise: east along the top, then out along the pier - a
 * hairpin over the sea at its end - and back, a chicane along the bottom and an
 * S up the left. The pier is narrow and the sea is close. */
static const tk_pt_t PIER_PTS[] = {
    {
        400, 160
    }
    , {570, 160}, {690, 180}, {730, 290}, {780, 390}, {870, 400},
    {
        920, 450
    }
    , {880, 515}, {740, 515}, {650, 580}, {660, 720}, {600, 850},
    {
        460, 870
    }
    , {370, 820}, {280, 870}, {170, 820}, {150, 680}, {220, 560},
    {
        150, 440
    }
    , {150, 300}, {190, 160}, {270, 160},
};
static const tk_feature_t PIER_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1100, 1101, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1982, 1983, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 480, 560, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 850, 930, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1450, 1530, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2250, 2330, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1183, 1208, -8, 8
    }
    ,
    {
        TK_F_SAND, 593, 797, -33, -20
    }
    ,
    {
        TK_F_SAND, 968, 1061, 20, 33
    }
    ,
    {
        TK_F_SAND, 254, 333, -33, -20
    }
    ,
    {
        TK_F_SAND, 2042, 2119, 20, 33
    }
    ,
};
const tk_def_t TK_PIER = {
    .name = "PEEL PIER", .pts = PIER_PTS, .n_pts = sizeof PIER_PTS / sizeof PIER_PTS[0],
    .half_w = 20, .verge = 13,
    .features = PIER_FEATURES, .n_features = sizeof PIER_FEATURES / sizeof PIER_FEATURES[0],
    .laps = 3, .theme = TK_THEME_BEACH,
};

/* Chestnut Rise, clockwise: east along the top into a paperclip - down,
 * a hairpin, up, a hairpin, down - west along the bottom and up the left
 * through two esses. */
static const tk_pt_t CHESTNUT_PTS[] = {
    {
        400, 150
    }
    , {570, 150}, {700, 160}, {820, 200}, {880, 300}, {880, 500},
    {
        880, 680
    }
    , {850, 780}, {790, 810}, {760, 740}, {760, 560}, {760, 400},
    {
        745, 310
    }
    , {700, 280}, {655, 310}, {640, 420}, {640, 600}, {640, 780},
    {
        600, 860
    }
    , {470, 880}, {330, 870}, {230, 850}, {150, 760}, {200, 640},
    {
        140, 520
    }
    , {200, 400}, {150, 280}, {200, 150}, {270, 150},
};
static const tk_feature_t CHESTNUT_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1250, 1251, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 2350, 2351, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 560, 640, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1450, 1530, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 2050, 2130, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 3100, 3180, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1180, 1205, -8, 8
    }
    ,
    {
        TK_F_SAND, 1593, 1747, 20, 33
    }
    ,
    {
        TK_F_SAND, 1013, 1151, -33, -20
    }
    ,
    {
        TK_F_SAND, 2237, 2320, -33, -20
    }
    ,
    {
        TK_F_SAND, 2752, 2831, -33, -20
    }
    ,
};
static const tk_pt_t CHESTNUT_CUT[] = { {874, 730}, {764, 730} };
const tk_def_t TK_CHESTNUT = {
    .name = "CHESTNUT RISE", .pts = CHESTNUT_PTS, .n_pts = sizeof CHESTNUT_PTS / sizeof CHESTNUT_PTS[0],
    .half_w = 20, .verge = 13,
    .features = CHESTNUT_FEATURES, .n_features = sizeof CHESTNUT_FEATURES / sizeof CHESTNUT_FEATURES[0],
    .cut = CHESTNUT_CUT, .n_cut = sizeof CHESTNUT_CUT / sizeof CHESTNUT_CUT[0],
    .lake = {420, 520}, .lake_r = {120, 190},
    .laps = 3, .theme = TK_THEME_WOODS,
};

/* Copper Gulch, anticlockwise: up the right side, then west through the gulch
 * - a run of tight S-bends with red sand on every outside - down the left,
 * round the bowl and along the bottom's chicane home. */
static const tk_pt_t COPPER_PTS[] = {
    {
        880, 620
    }
    , {880, 450}, {860, 300}, {790, 180}, {690, 150}, {605, 225},
    {
        510, 165
    }
    , {420, 235}, {330, 165}, {230, 170}, {150, 260}, {160, 420},
    {
        250, 520
    }
    , {180, 640}, {200, 790}, {320, 880}, {470, 880}, {580, 820},
    {
        680, 880
    }
    , {800, 900}, {880, 840}, {880, 750},
};
static const tk_feature_t COPPER_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1180, 1181, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 2118, 2119, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 470, 550, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 850, 930, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1500, 1580, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2350, 2430, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1290, 1315, -8, 8
    }
    ,
    {
        TK_F_SAND, 1526, 1594, -33, -20
    }
    ,
    {
        TK_F_SAND, 2257, 2321, -33, -20
    }
    ,
    {
        TK_F_SAND, 536, 598, 20, 33
    }
    ,
    {
        TK_F_SAND, 888, 950, -33, -20
    }
    ,
    {
        TK_F_SAND, 656, 717, -33, -20
    }
    ,
    {
        TK_F_SAND, 771, 832, 20, 33
    }
    ,
};
const tk_def_t TK_COPPER = {
    .name = "COPPER GULCH", .pts = COPPER_PTS, .n_pts = sizeof COPPER_PTS / sizeof COPPER_PTS[0],
    .half_w = 20, .verge = 13,
    .features = COPPER_FEATURES, .n_features = sizeof COPPER_FEATURES / sizeof COPPER_FEATURES[0],
    .lake = {560, 560}, .lake_r = {170, 120},
    .laps = 3, .theme = TK_THEME_CANYON,
};

/* Comet Trail: down the comet's tail on a long diagonal, a hairpin at its
 * end, back up the other side through a wavy run, then round the comet's head
 * - one long bend that keeps on turning. */
static const tk_pt_t COMET_PTS[] = {
    {
        680, 555
    }
    , {790, 676}, {870, 780}, {880, 870}, {800, 905}, {720, 850},
    {
        650, 770
    }
    , {580, 700}, {530, 630}, {470, 575}, {400, 515}, {290, 480},
    {
        170, 420
    }
    , {120, 300}, {170, 170}, {300, 115}, {430, 160}, {480, 280},
    {
        520, 380
    }
    , {587, 454},
};
static const tk_feature_t COMET_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 900, 901, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 1600, 1601, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 380, 460, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 800, 880, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1300, 1380, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 1950, 2030, -6, -6
    }
    ,
    {
        TK_F_BOOST, 930, 955, -8, 8
    }
    ,
    {
        TK_F_SAND, 338, 515, -33, -20
    }
    ,
};
const tk_def_t TK_COMET = {
    .name = "COMET TRAIL", .pts = COMET_PTS, .n_pts = sizeof COMET_PTS / sizeof COMET_PTS[0],
    .half_w = 20, .verge = 13,
    .features = COMET_FEATURES, .n_features = sizeof COMET_FEATURES / sizeof COMET_FEATURES[0],
    .lake = {300, 300}, .lake_r = {80, 80},
    .laps = 3, .theme = TK_THEME_NIGHT,
};

/* Golden Acres, anticlockwise round the farm: east along the bottom, up the
 * right, then west along the top through two square-cut bays in the field
 * - down, across, up, twice - and down the left home. */
static const tk_pt_t GOLDEN_PTS[] = {
    {
        430, 870
    }
    , {600, 870}, {750, 860}, {860, 790}, {880, 620}, {880, 420},
    {
        860, 260
    }
    , {790, 180}, {705, 175}, {690, 250}, {690, 330}, {655, 390},
    {
        605, 390
    }
    , {570, 330}, {570, 250}, {555, 180}, {470, 175}, {450, 250},
    {
        450, 330
    }
    , {415, 390}, {365, 390}, {330, 330}, {330, 250}, {315, 180},
    {
        230, 170
    }
    , {150, 240}, {140, 420}, {140, 620}, {160, 770}, {220, 870},
    {
        300, 870
    }
    ,
};
static const tk_feature_t GOLDEN_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 980, 981, -14, 14
    }
    ,
    {
        TK_F_ITEMS, 2700, 2701, -14, 14
    }
    ,
    {
        TK_F_SEEDS, 450, 530, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1250, 1330, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1700, 1780, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2300, 2380, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2650, 2675, -8, 8
    }
    ,
    {
        TK_F_SAND, 1657, 1819, 20, 33
    }
    ,
    {
        TK_F_SAND, 1375, 1511, -33, -20
    }
    ,
    {
        TK_F_SAND, 1971, 2106, -33, -20
    }
    ,
    {
        TK_F_SAND, 1088, 1222, 20, 33
    }
    ,
};
const tk_def_t TK_GOLDEN = {
    .name = "GOLDEN ACRES", .pts = GOLDEN_PTS, .n_pts = sizeof GOLDEN_PTS / sizeof GOLDEN_PTS[0],
    .half_w = 20, .verge = 13,
    .features = GOLDEN_FEATURES, .n_features = sizeof GOLDEN_FEATURES / sizeof GOLDEN_FEATURES[0],
    .lake = {510, 650}, .lake_r = {230, 110},
    .laps = 3, .theme = TK_THEME_FIELDS,
};

/* Glacier Gate: east through the gate - two straights side by side between
 * two frozen lobes - round the right lobe on ice, back west through the gate's
 * chicane and round the left lobe. */
static const tk_pt_t GLACIER_PTS[] = {
    {
        540, 430
    }
    , {710, 430}, {810, 390}, {880, 260}, {950, 330}, {950, 520},
    {
        930, 700
    }
    , {860, 800}, {760, 760}, {700, 560}, {620, 560}, {540, 600},
    {
        460, 560
    }
    , {320, 560}, {250, 700}, {150, 800}, {80, 690}, {80, 480},
    {
        100, 280
    }
    , {180, 220}, {260, 330}, {320, 430}, {410, 430},
};
static const tk_feature_t GLACIER_FEATURES[] = {
    {
        TK_F_ITEMS, 160, 161, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1180, 1181, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1878, 1879, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 420, 500, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 900, 980, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1500, 1580, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2200, 2280, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1183, 1208, -8, 8
    }
    ,
    {
        TK_F_SAND, 992, 1170, -30, -18
    }
    ,
    {
        TK_F_SAND, 2617, 2766, -30, -18
    }
    ,
    {
        TK_F_SAND, 402, 547, -30, -18
    }
    ,
    {
        TK_F_ICE, 560, 900, -18, 18
    }
    ,
};
const tk_def_t TK_GLACIER = {
    .name = "GLACIER GATE", .pts = GLACIER_PTS, .n_pts = sizeof GLACIER_PTS / sizeof GLACIER_PTS[0],
    .half_w = 18, .verge = 12,
    .features = GLACIER_FEATURES, .n_features = sizeof GLACIER_FEATURES / sizeof GLACIER_FEATURES[0],
    .lake = {860, 500}, .lake_r = {50, 120},
    .laps = 3, .theme = TK_THEME_SNOW,
};

/* Riptide Rocks: up the left, east along the top and then down, up and down
 * three columns between the rocks - two hairpins, a sand cut across the
 * first one's foot - round the bottom-right and west along the shore
 * through a chicane. */
static const tk_pt_t RIPTIDE_PTS[] = {
    {
        140, 520
    }
    , {140, 350}, {160, 230}, {240, 160}, {420, 150}, {520, 180},
    {
        560, 280
    }
    , {560, 450}, {570, 560}, {620, 630}, {680, 560}, {680, 450},
    {
        680, 280
    }
    , {690, 190}, {740, 150}, {790, 190}, {800, 280}, {800, 450},
    {
        810, 560
    }
    , {860, 650}, {900, 760}, {850, 870}, {700, 890}, {560, 860},
    {
        450, 900
    }
    , {330, 870}, {200, 880}, {140, 780}, {140, 650},
};
static const tk_feature_t RIPTIDE_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1550, 1551, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 2700, 2701, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 620, 700, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1150, 1230, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1880, 1960, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2950, 3030, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2236, 2261, -8, 8
    }
    ,
    {
        TK_F_SAND, 1610, 1799, -30, -18
    }
    ,
    {
        TK_F_SAND, 643, 734, -30, -18
    }
    ,
    {
        TK_F_SAND, 3125, 3209, -30, -18
    }
    ,
    {
        TK_F_SAND, 1130, 1212, 18, 30
    }
    ,
};
static const tk_pt_t RIPTIDE_CUT[] = { {568, 592}, {672, 592} };
const tk_def_t TK_RIPTIDE = {
    .name = "RIPTIDE ROCKS", .pts = RIPTIDE_PTS, .n_pts = sizeof RIPTIDE_PTS / sizeof RIPTIDE_PTS[0],
    .half_w = 18, .verge = 12,
    .features = RIPTIDE_FEATURES, .n_features = sizeof RIPTIDE_FEATURES / sizeof RIPTIDE_FEATURES[0],
    .cut = RIPTIDE_CUT, .n_cut = sizeof RIPTIDE_CUT / sizeof RIPTIDE_CUT[0],
    .laps = 3, .theme = TK_THEME_BEACH,
};

/* Dust Devil, anticlockwise: up the right, west along the top with a notch
 * dug down into it (a sand cut across its mouth), then a slalom down the left
 * and another along the bottom - red sand outside every swerve. */
static const tk_pt_t DEVIL_PTS[] = {
    {
        880, 600
    }
    , {880, 430}, {870, 300}, {820, 190}, {700, 150}, {600, 170},
    {
        565, 280
    }
    , {530, 370}, {470, 370}, {435, 280}, {400, 170}, {300, 150},
    {
        180, 180
    }
    , {140, 300}, {215, 385}, {140, 465}, {215, 545}, {140, 625},
    {
        200, 720
    }
    , {220, 850}, {320, 890}, {420, 835}, {520, 890}, {620, 835},
    {
        720, 890
    }
    , {840, 880}, {880, 800}, {880, 730},
};
static const tk_feature_t DEVIL_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1421, 1422, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 2719, 2720, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 560, 640, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1200, 1280, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1900, 1980, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2650, 2730, -6, -6
    }
    ,
    {
        TK_F_BOOST, 468, 493, -8, 8
    }
    ,
    {
        TK_F_SAND, 851, 957, -30, -18
    }
    ,
    {
        TK_F_SAND, 623, 682, 18, 30
    }
    ,
    {
        TK_F_SAND, 1126, 1184, 18, 30
    }
    ,
    {
        TK_F_SAND, 1938, 1996, 18, 30
    }
    ,
    {
        TK_F_SAND, 2413, 2470, -30, -18
    }
    ,
    {
        TK_F_SAND, 2646, 2703, -30, -18
    }
    ,
    {
        TK_F_SAND, 1600, 1656, -30, -18
    }
    ,
};
static const tk_pt_t DEVIL_CUT[] = { {566, 280}, {434, 280} };
const tk_def_t TK_DEVIL = {
    .name = "DUST DEVIL", .pts = DEVIL_PTS, .n_pts = sizeof DEVIL_PTS / sizeof DEVIL_PTS[0],
    .half_w = 18, .verge = 12,
    .features = DEVIL_FEATURES, .n_features = sizeof DEVIL_FEATURES / sizeof DEVIL_FEATURES[0],
    .cut = DEVIL_CUT, .n_cut = sizeof DEVIL_CUT / sizeof DEVIL_CUT[0],
    .lake = {700, 560}, .lake_r = {90, 120},
    .laps = 3, .theme = TK_THEME_CANYON,
};

/* Oaken Knot, clockwise round a three-leaved knot: west along the bottom,
 * round the left leaf, a sharp left into the knot's heart, round the top leaf,
 * another into the heart, round the right leaf and home. */
static const tk_pt_t OAKEN_PTS[] = {
    {
        520, 790
    }
    , {370, 790}, {262, 798}, {159, 732}, {132, 612}, {198, 509},
    {
        318, 482
    }
    , {430, 450}, {390, 325}, {375, 211}, {445, 120}, {559, 105},
    {
        650, 175
    }
    , {665, 289}, {610, 450}, {722, 482}, {842, 509}, {908, 612},
    {
        881, 732
    }
    , {778, 798}, {650, 790},
};
static const tk_feature_t OAKEN_FEATURES[] = {
    {
        TK_F_ITEMS, 160, 161, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 980, 981, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1698, 1699, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 380, 460, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 700, 780, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1300, 1380, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2000, 2080, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1220, 1245, -8, 8
    }
    ,
    {
        TK_F_SAND, 1738, 1816, 18, 30
    }
    ,
    {
        TK_F_SAND, 838, 914, 18, 30
    }
    ,
};
const tk_def_t TK_OAKEN = {
    .name = "OAKEN KNOT", .pts = OAKEN_PTS, .n_pts = sizeof OAKEN_PTS / sizeof OAKEN_PTS[0],
    .half_w = 18, .verge = 12,
    .features = OAKEN_FEATURES, .n_features = sizeof OAKEN_FEATURES / sizeof OAKEN_FEATURES[0],
    .lake = {520, 560}, .lake_r = {60, 50},
    .laps = 3, .theme = TK_THEME_WOODS,
};

/* Starfall, clockwise round a five-pointed star: west along its foot,
 * then in and out of its points - three hairpins at the tips, a sharp left
 * at every corner between them, a sand cut across the top tip. */
static const tk_pt_t STAR_PTS[] = {
    {
        520, 858
    }
    , {380, 858}, {305, 850}, {270, 800}, {297, 593}, {210, 504},
    {
        135, 395
    }
    , {260, 351}, {382, 330}, {440, 221}, {520, 115}, {600, 221},
    {
        658, 330
    }
    , {780, 351}, {905, 395}, {830, 504}, {743, 593}, {770, 800},
    {
        735, 850
    }
    , {660, 858},
};
static const tk_feature_t STAR_FEATURES[] = {
    {
        TK_F_ITEMS, 147, 148, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 941, 942, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1847, 1848, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 420, 500, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1250, 1330, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 1550, 1630, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2300, 2380, -6, -6
    }
    ,
    {
        TK_F_BOOST, 2450, 2475, -8, 8
    }
    ,
    {
        TK_F_SAND, 474, 549, 18, 30
    }
    ,
    {
        TK_F_SAND, 719, 794, -30, -18
    }
    ,
    {
        TK_F_SAND, 1762, 1837, -30, -18
    }
    ,
};
static const tk_pt_t STAR_CUT[] = { {462, 190}, {578, 190} };
const tk_def_t TK_STAR = {
    .name = "STARFALL", .pts = STAR_PTS, .n_pts = sizeof STAR_PTS / sizeof STAR_PTS[0],
    .half_w = 18, .verge = 12,
    .features = STAR_FEATURES, .n_features = sizeof STAR_FEATURES / sizeof STAR_FEATURES[0],
    .cut = STAR_CUT, .n_cut = sizeof STAR_CUT / sizeof STAR_CUT[0],
    .lake = {520, 500}, .lake_r = {80, 80},
    .laps = 3, .theme = TK_THEME_NIGHT,
};

/* Kode K, clockwise round a K as big as the world: up its back, along its
 * top, down into the notch, out along the upper arm to a hairpin, back to the
 * crotch, out along the lower arm to another, back into the lower notch and
 * home along its foot. */
static const tk_pt_t KODEK_PTS[] = {
    {
        120, 560
    }
    , {120, 400}, {125, 250}, {165, 150}, {240, 120}, {300, 140},
    {
        330, 230
    }
    , {335, 360}, {350, 440}, {395, 455}, {475, 375}, {620, 250},
    {
        720, 155
    }
    , {800, 118}, {870, 120}, {910, 170}, {880, 230}, {790, 320},
    {
        690, 425
    }
    , {620, 485}, {625, 545}, {720, 650}, {820, 760}, {870, 840},
    {
        850, 895
    }
    , {770, 905}, {670, 875}, {560, 795}, {460, 715}, {395, 670},
    {
        355, 690
    }
    , {340, 770}, {325, 860}, {260, 905}, {170, 890}, {120, 810},
    {
        120, 700
    }
    ,
};
static const tk_feature_t KODEK_FEATURES[] = {
    {
        TK_F_ITEMS, 170, 171, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 1250, 1251, -12, 12
    }
    ,
    {
        TK_F_ITEMS, 2417, 2418, -12, 12
    }
    ,
    {
        TK_F_SEEDS, 520, 600, -8, -8
    }
    ,
    {
        TK_F_SEEDS, 1100, 1180, 8, 8
    }
    ,
    {
        TK_F_SEEDS, 2050, 2130, 0, 0
    }
    ,
    {
        TK_F_SEEDS, 2900, 2980, -6, -6
    }
    ,
    {
        TK_F_BOOST, 1350, 1375, -8, 8
    }
    ,
    {
        TK_F_SAND, 1489, 1638, -30, -18
    }
    ,
    {
        TK_F_SAND, 3269, 3399, -30, -18
    }
    ,
    {
        TK_F_SAND, 2457, 2579, -30, -18
    }
    ,
    {
        TK_F_SAND, 851, 951, 18, 30
    }
    ,
};
const tk_def_t TK_KODEK = {
    .name = "KODE K", .pts = KODEK_PTS, .n_pts = sizeof KODEK_PTS / sizeof KODEK_PTS[0],
    .half_w = 18, .verge = 12,
    .features = KODEK_FEATURES, .n_features = sizeof KODEK_FEATURES / sizeof KODEK_FEATURES[0],
    .laps = 3, .theme = TK_THEME_PARK,
};

/* ------------------------------------------------------------------------
 * The 1.4.0's worlds (worlds.h), two circuits of each so far, all with ramps,
 * plates and slipstreams. TK_F_ARCH spans are the hoops over the road; marks
 * are the landmarks, all beyond the walls.
 * ------------------------------------------------------------------------ */
/* Inside Kode: a copper trace routed over the board, corners cut at 45 degrees. Along the edge by the pins, up between
 * the chips, back across the top through the USB cable - a tunnel of light after a jump - and home down the left. */
static const tk_pt_t INSIDE_PTS[] = {
    { 431, 930 }, { 496, 930 }, { 562, 930 }, { 628, 930 }, { 694, 930 }, { 759, 930 }, { 825, 930 },
    { 881, 899 }, { 924, 851 }, { 930, 786 }, { 930, 720 }, { 930, 654 }, { 930, 588 }, { 902, 532 },
    { 854, 487 }, { 789, 480 }, { 723, 480 }, { 665, 455 }, { 619, 409 }, { 600, 348 }, { 614, 286 },
    { 661, 239 }, { 721, 220 }, { 787, 220 }, { 852, 220 }, { 902, 182 }, { 890, 121 }, { 841, 77 },
    { 776, 72 }, { 710, 72 }, { 644, 72 }, { 579, 72 }, { 513, 72 }, { 447, 72 }, { 381, 72 },
    { 316, 72 }, { 250, 72 }, { 190, 92 }, { 143, 139 }, { 99, 187 }, { 90, 251 }, { 90, 317 },
    { 93, 383 }, { 133, 433 }, { 186, 469 }, { 252, 470 }, { 318, 471 }, { 370, 510 }, { 408, 561 },
    { 410, 627 }, { 404, 692 }, { 360, 740 }, { 304, 770 }, { 238, 770 }, { 173, 774 }, { 124, 817 },
    { 121, 879 }, { 169, 924 }, { 233, 930 }, { 299, 930 }, { 365, 930 },
};
static const tk_feature_t INSIDE_FEATURES[] = {
    { TK_F_ITEMS, 150, 151, -12, 12 },
    { TK_F_RAMP, 60, 88, 2, 16 },
    { TK_F_BOOST, 215, 241, -15, -3 },
    { TK_F_SEEDS, 410, 480, 0, 0 },
    { TK_F_BOOST, 640, 666, -8, 8 },
    { TK_F_SEEDS, 980, 1050, -6, -6 },
    { TK_F_ITEMS, 1490, 1491, -12, 12 },
    { TK_F_SAND, 1560, 1740, 18, 30 },
    { TK_F_RAMP, 1840, 1868, -8, 8 },
    { TK_F_ARCH, 2050, 2330, 0, 0 },
    { TK_F_BOOST, 2130, 2156, -8, 8 },
    { TK_F_SEEDS, 2200, 2280, 0, 0 },
    { TK_F_ITEMS, 2650, 2651, -12, 12 },
    { TK_F_SAND, 2850, 2990, 18, 30 },
    { TK_F_SAND, 3110, 3300, -30, -18 },
    { TK_F_SEEDS, 3390, 3460, 6, 6 },
    { TK_F_SAND, 3530, 3720, 18, 30 },
    { TK_F_ITEMS, 3840, 3841, -12, 12 },
};
static const tk_decor_t INSIDE_MARKS[] = {
    { 985, 985, TK_D_MARK2 }, { 36, 36, TK_D_MARK }, { 500, 146, TK_D_MARK2 },
    { 640, 640, TK_D_MARK }, { 200, 620, TK_D_MARK }, { 770, 340, TK_D_MARK2 },
    { 800, 780, TK_D_MARK }, { 480, 850, TK_D_MARK2 },
};
const tk_def_t TK_INSIDE = {
    .name = "INSIDE KODE", .pts = INSIDE_PTS, .n_pts = sizeof INSIDE_PTS / sizeof INSIDE_PTS[0],
    .half_w = 18, .verge = 12,
    .features = INSIDE_FEATURES, .n_features = sizeof INSIDE_FEATURES / sizeof INSIDE_FEATURES[0],
    .laps = 3, .theme = TK_THEME_KODE, .rules = 1,
    .marks = INSIDE_MARKS, .n_marks = sizeof INSIDE_MARKS / sizeof INSIDE_MARKS[0],
};

/* Neon Rain: round the blocks of a wet city, every corner a square one. West along the front, a dog-leg through the old
 * quarter, down into the square and out, then the avenue: a jump and the gantries. */
static const tk_pt_t NEON_PTS[] = {
    { 633, 900 }, { 571, 900 }, { 509, 900 }, { 447, 900 }, { 385, 900 }, { 323, 900 }, { 261, 900 },
    { 199, 900 }, { 140, 885 }, { 120, 829 }, { 120, 767 }, { 120, 705 }, { 145, 651 }, { 205, 640 },
    { 267, 640 }, { 324, 621 }, { 340, 563 }, { 340, 501 }, { 339, 439 }, { 301, 394 }, { 240, 390 },
    { 178, 390 }, { 127, 359 }, { 120, 298 }, { 120, 236 }, { 120, 174 }, { 155, 126 }, { 216, 120 },
    { 278, 120 }, { 340, 120 }, { 402, 120 }, { 464, 120 }, { 522, 137 }, { 540, 194 }, { 540, 256 },
    { 540, 318 }, { 543, 379 }, { 588, 419 }, { 650, 420 }, { 708, 406 }, { 730, 351 }, { 730, 289 },
    { 730, 227 }, { 732, 165 }, { 773, 122 }, { 835, 120 }, { 889, 145 }, { 900, 205 }, { 900, 267 },
    { 900, 329 }, { 900, 391 }, { 900, 453 }, { 900, 515 }, { 900, 577 }, { 900, 639 }, { 900, 701 },
    { 900, 763 }, { 900, 825 }, { 876, 880 }, { 819, 900 }, { 757, 900 }, { 695, 900 },
};
static const tk_feature_t NEON_FEATURES[] = {
    { TK_F_ITEMS, 140, 141, -15, 15 },
    { TK_F_BOOST, 250, 276, -19, -6 },
    { TK_F_RAMP, 60, 88, 2, 18 },
    { TK_F_SEEDS, 600, 670, 0, 0 },
    { TK_F_SAND, 870, 980, 22, 37 },
    { TK_F_SEEDS, 1000, 1070, -6, -6 },
    { TK_F_ITEMS, 1436, 1437, -15, 15 },
    { TK_F_SAND, 1510, 1650, -37, -22 },
    { TK_F_RAMP, 1665, 1693, -9, 9 },
    { TK_F_SEEDS, 1800, 1870, 6, 6 },
    { TK_F_ITEMS, 2120, 2121, -15, 15 },
    { TK_F_SAND, 2190, 2320, 22, 37 },
    { TK_F_BOOST, 2550, 2576, -9, 9 },
    { TK_F_SAND, 2620, 2750, -37, -22 },
    { TK_F_RAMP, 2930, 2958, -18, 0 },
    { TK_F_BOOST, 2930, 2956, 6, 18 },
    { TK_F_ARCH, 3180, 3490, 0, 0 },
    { TK_F_ITEMS, 3230, 3231, -15, 15 },
    { TK_F_BOOST, 3380, 3406, -9, 9 },
};
static const tk_decor_t NEON_MARKS[] = {
    { 52, 968, TK_D_MARK }, { 970, 970, TK_D_MARK }, { 560, 660, TK_D_MARK },
    { 230, 515, TK_D_MARK2 }, { 640, 300, TK_D_MARK }, { 400, 760, TK_D_MARK2 },
    { 470, 262, TK_D_MARK }, { 800, 520, TK_D_MARK }, { 60, 52, TK_D_MARK },
    { 700, 810, TK_D_MARK2 },
};
const tk_def_t TK_NEON = {
    .name = "NEON RAIN", .pts = NEON_PTS, .n_pts = sizeof NEON_PTS / sizeof NEON_PTS[0],
    .half_w = 22, .verge = 15,
    .features = NEON_FEATURES, .n_features = sizeof NEON_FEATURES / sizeof NEON_FEATURES[0],
    .laps = 3, .theme = TK_THEME_NEON, .rules = 1,
    .marks = NEON_MARKS, .n_marks = sizeof NEON_MARKS / sizeof NEON_MARKS[0],
};

/* Ember Peak: up the mountain's flank under stone arches, over the shoulder and round the rim of the crater, the lava on
 * the right all the way; then the long run down the west side, off a ledge. */
static const tk_pt_t EMBER_PTS[] = {
    { 400, 925 }, { 500, 925 }, { 600, 925 }, { 720, 922 }, { 840, 880 }, { 915, 790 }, { 925, 680 },
    { 880, 570 }, { 850, 450 }, { 872, 330 }, { 890, 210 }, { 820, 115 }, { 700, 100 }, { 620, 180 },
    { 625, 310 }, { 690, 440 }, { 695, 590 }, { 620, 720 }, { 485, 765 }, { 350, 720 }, { 275, 600 },
    { 300, 460 }, { 325, 320 }, { 275, 190 }, { 175, 130 }, { 95, 210 }, { 95, 350 }, { 110, 500 },
    { 90, 650 }, { 98, 790 }, { 170, 890 }, { 290, 925 },
};
static const tk_feature_t EMBER_FEATURES[] = {
    { TK_F_ITEMS, 190, 191, -13, 13 },
    { TK_F_RAMP, 90, 118, 2, 16 },
    { TK_F_BOOST, 280, 306, -16, -4 },
    { TK_F_SEEDS, 480, 560, 0, 0 },
    { TK_F_ARCH, 800, 960, 0, 0 },
    { TK_F_BOOST, 880, 906, -8, 8 },
    { TK_F_ITEMS, 1040, 1041, -13, 13 },
    { TK_F_SAND, 1180, 1380, 20, 33 },
    { TK_F_SEEDS, 1450, 1520, -6, -6 },
    { TK_F_ITEMS, 1860, 1861, -13, 13 },
    { TK_F_SAND, 2020, 2420, -33, -20 },
    { TK_F_SEEDS, 2150, 2230, 6, 6 },
    { TK_F_BOOST, 2690, 2716, -8, 8 },
    { TK_F_SAND, 3010, 3170, 20, 33 },
    { TK_F_RAMP, 3290, 3318, -8, 8 },
    { TK_F_ARCH, 3520, 3750, 0, 0 },
    { TK_F_BOOST, 3610, 3636, -8, 8 },
    { TK_F_SEEDS, 3680, 3750, 0, 0 },
    { TK_F_ITEMS, 3990, 3991, -13, 13 },
};
static const tk_decor_t EMBER_MARKS[] = {
    { 485, 560, TK_D_MARK }, { 985, 985, TK_D_MARK2 }, { 540, 300, TK_D_MARK2 },
    { 200, 420, TK_D_MARK }, { 780, 640, TK_D_MARK2 }, { 778, 330, TK_D_MARK },
    { 40, 40, TK_D_MARK }, { 200, 780, TK_D_MARK }, { 560, 845, TK_D_MARK2 },
    { 400, 60, TK_D_MARK },
};
const tk_def_t TK_EMBER = {
    .name = "EMBER PEAK", .pts = EMBER_PTS, .n_pts = sizeof EMBER_PTS / sizeof EMBER_PTS[0],
    .half_w = 20, .verge = 13,
    .features = EMBER_FEATURES, .n_features = sizeof EMBER_FEATURES / sizeof EMBER_FEATURES[0],
    .lake = {485, 560}, .lake_r = {118, 108},
    .laps = 3, .theme = TK_THEME_VOLCANO, .rules = 1,
    .marks = EMBER_MARKS, .n_marks = sizeof EMBER_MARKS / sizeof EMBER_MARKS[0],
};

/* Sunken Garden: wide and slow to turn, as the sea is. North past the wreck, down a long S through the coral, round the
 * head of the weed and home between a whale's ribs. */
static const tk_pt_t SUNKEN_PTS[] = {
    { 925, 640 }, { 925, 520 }, { 915, 380 }, { 850, 240 }, { 720, 150 }, { 570, 125 }, { 440, 195 },
    { 412, 330 }, { 490, 450 }, { 620, 530 }, { 650, 660 }, { 550, 750 }, { 410, 700 }, { 330, 570 },
    { 300, 420 }, { 262, 285 }, { 208, 190 }, { 130, 195 }, { 80, 310 }, { 90, 470 }, { 100, 640 },
    { 130, 790 }, { 240, 890 }, { 400, 925 }, { 560, 920 }, { 720, 930 }, { 860, 905 }, { 925, 790 },
};
static const tk_feature_t SUNKEN_FEATURES[] = {
    { TK_F_ITEMS, 150, 151, -18, 18 },
    { TK_F_RAMP, 44, 72, 2, 18 },
    { TK_F_BOOST, 300, 326, -18, -5 },
    { TK_F_BOOST, 500, 526, -9, 9 },
    { TK_F_SEEDS, 740, 820, 0, 0 },
    { TK_F_SEEDS, 1100, 1180, -8, -8 },
    { TK_F_SAND, 1420, 1640, -40, -24 },
    { TK_F_ITEMS, 1870, 1871, -18, 18 },
    { TK_F_BOOST, 2020, 2046, -9, 9 },
    { TK_F_SAND, 2270, 2430, 24, 40 },
    { TK_F_RAMP, 2590, 2618, -9, 9 },
    { TK_F_SEEDS, 2850, 2930, 6, 6 },
    { TK_F_ARCH, 3250, 3510, 0, 0 },
    { TK_F_BOOST, 3530, 3556, -9, 9 },
    { TK_F_SEEDS, 3610, 3690, -6, -6 },
    { TK_F_ITEMS, 3970, 3971, -18, 18 },
};
static const tk_decor_t SUNKEN_MARKS[] = {
    { 965, 60, TK_D_MARK }, { 740, 370, TK_D_MARK }, { 200, 500, TK_D_MARK2 },
    { 780, 620, TK_D_MARK2 }, { 500, 280, TK_D_MARK2 }, { 520, 840, TK_D_MARK2 },
    { 50, 970, TK_D_MARK }, { 420, 560, TK_D_MARK2 }, { 30, 60, TK_D_MARK2 },
    { 760, 800, TK_D_MARK2 }, { 230, 650, TK_D_MARK2 },
};
const tk_def_t TK_SUNKEN = {
    .name = "SUNKEN GARDEN", .pts = SUNKEN_PTS, .n_pts = sizeof SUNKEN_PTS / sizeof SUNKEN_PTS[0],
    .half_w = 24, .verge = 16,
    .features = SUNKEN_FEATURES, .n_features = sizeof SUNKEN_FEATURES / sizeof SUNKEN_FEATURES[0],
    .lake = {760, 390}, .lake_r = {70, 90},
    .laps = 3, .theme = TK_THEME_SEA, .rules = 1,
    .marks = SUNKEN_MARKS, .n_marks = sizeof SUNKEN_MARKS / sizeof SUNKEN_MARKS[0],
};

/* Coil Run: the wireless charger's coil, one endless bend. Round the outside and in, a tunnel of light through its heart
 * where the bend turns over, then all the way out again beside the road in, and a hairpin at the end of the wire. */
static const tk_pt_t COIL_PTS[] = {
    { 455, 923 }, { 505, 923 }, { 555, 923 }, { 604, 917 }, { 653, 904 }, { 699, 885 }, { 742, 859 },
    { 781, 829 }, { 816, 793 }, { 845, 753 }, { 869, 709 }, { 886, 662 }, { 897, 613 }, { 900, 564 },
    { 897, 514 }, { 886, 465 }, { 868, 419 }, { 843, 375 }, { 812, 336 }, { 776, 302 }, { 734, 274 },
    { 689, 253 }, { 641, 239 }, { 592, 233 }, { 542, 235 }, { 493, 246 }, { 447, 264 }, { 404, 289 },
    { 366, 322 }, { 335, 361 }, { 310, 404 }, { 294, 451 }, { 287, 501 }, { 289, 550 }, { 300, 599 },
    { 320, 645 }, { 349, 685 }, { 385, 720 }, { 427, 746 }, { 474, 763 }, { 523, 770 }, { 573, 768 },
    { 619, 749 }, { 653, 714 }, { 669, 667 }, { 663, 617 }, { 637, 575 }, { 596, 548 }, { 547, 540 },
    { 500, 526 }, { 463, 493 }, { 443, 448 }, { 444, 398 }, { 466, 354 }, { 504, 323 }, { 552, 311 },
    { 602, 311 }, { 651, 321 }, { 697, 341 }, { 737, 370 }, { 771, 407 }, { 797, 449 }, { 815, 496 },
    { 823, 545 }, { 822, 595 }, { 812, 644 }, { 793, 690 }, { 766, 732 }, { 733, 769 }, { 693, 799 },
    { 649, 823 }, { 602, 838 }, { 553, 846 }, { 503, 846 }, { 453, 846 }, { 403, 846 }, { 353, 846 },
    { 303, 846 }, { 253, 846 }, { 204, 848 }, { 177, 886 }, { 206, 922 }, { 255, 923 }, { 305, 923 },
    { 355, 923 }, { 405, 923 },
};
static const tk_feature_t COIL_FEATURES[] = {
    { TK_F_ITEMS, 150, 151, -12, 12 },
    { TK_F_RAMP, 24, 52, -15, -1 },
    { TK_F_BOOST, 300, 326, -15, -3 },
    { TK_F_SEEDS, 520, 600, -8, -8 },
    { TK_F_BOOST, 800, 826, 3, 15 },
    { TK_F_SAND, 980, 1160, 18, 30 },
    { TK_F_ITEMS, 1330, 1331, -12, 12 },
    { TK_F_SEEDS, 1450, 1530, 8, 8 },
    { TK_F_BOOST, 1680, 1706, -15, -3 },
    { TK_F_SAND, 1760, 1910, 18, 30 },
    { TK_F_ARCH, 2060, 2660, 0, 0 },
    { TK_F_BOOST, 2130, 2156, -14, -2 },
    { TK_F_SEEDS, 2350, 2430, 0, 0 },
    { TK_F_BOOST, 2560, 2586, 2, 14 },
    { TK_F_ITEMS, 2760, 2761, -12, 12 },
    { TK_F_SAND, 2900, 3080, -30, -18 },
    { TK_F_SEEDS, 3180, 3260, 6, 6 },
    { TK_F_ITEMS, 3440, 3441, -12, 12 },
    { TK_F_RAMP, 3612, 3640, -8, 8 },
    { TK_F_BOOST, 3820, 3846, -8, 8 },
    { TK_F_SAND, 3920, 4050, 18, 30 },
    { TK_F_SEEDS, 4110, 4180, 0, 0 },
};
static const tk_decor_t COIL_MARKS[] = {
    { 60, 60, TK_D_MARK }, { 60, 250, TK_D_MARK2 }, { 940, 60, TK_D_MARK2 },
    { 975, 940, TK_D_MARK }, { 520, 650, TK_D_MARK2 }, { 590, 385, TK_D_MARK },
    { 60, 620, TK_D_MARK2 }, { 760, 985, TK_D_MARK2 }, { 220, 225, TK_D_MARK },
};
const tk_def_t TK_COIL = {
    .name = "COIL RUN", .pts = COIL_PTS, .n_pts = sizeof COIL_PTS / sizeof COIL_PTS[0],
    .half_w = 18, .verge = 12,
    .features = COIL_FEATURES, .n_features = sizeof COIL_FEATURES / sizeof COIL_FEATURES[0],
    .laps = 3, .theme = TK_THEME_KODE, .rules = 1,
    .marks = COIL_MARKS, .n_marks = sizeof COIL_MARKS / sizeof COIL_MARKS[0],
};

/* Bolt Avenue: the widest and fastest, in the shape of a lightning bolt. Down its long edge three jumps in a row, left,
 * right and left; home flat out under the gantries. */
static const tk_pt_t BOLT_PTS[] = {
    { 622, 65 }, { 655, 65 }, { 688, 65 }, { 721, 65 }, { 754, 65 }, { 788, 65 }, { 820, 67 },
    { 849, 83 }, { 864, 112 }, { 863, 144 }, { 846, 173 }, { 829, 201 }, { 811, 229 }, { 793, 257 },
    { 775, 285 }, { 758, 313 }, { 741, 342 }, { 739, 374 }, { 754, 403 }, { 783, 419 }, { 816, 423 },
    { 841, 443 }, { 851, 475 }, { 841, 506 }, { 815, 527 }, { 788, 546 }, { 761, 565 }, { 734, 584 },
    { 707, 603 }, { 680, 622 }, { 653, 641 }, { 626, 660 }, { 598, 679 }, { 571, 698 }, { 544, 717 },
    { 517, 736 }, { 490, 755 }, { 463, 774 }, { 436, 793 }, { 409, 812 }, { 380, 828 }, { 347, 827 },
    { 321, 808 }, { 309, 778 }, { 316, 746 }, { 333, 717 }, { 349, 688 }, { 351, 656 }, { 336, 627 },
    { 307, 611 }, { 274, 610 }, { 241, 610 }, { 208, 610 }, { 175, 610 }, { 142, 606 }, { 117, 586 },
    { 107, 554 }, { 116, 523 }, { 133, 494 }, { 150, 466 }, { 166, 437 }, { 183, 409 }, { 200, 380 },
    { 217, 352 }, { 233, 323 }, { 250, 295 }, { 267, 266 }, { 284, 237 }, { 301, 209 }, { 317, 180 },
    { 334, 152 }, { 351, 123 }, { 368, 95 }, { 391, 72 }, { 423, 65 }, { 456, 65 }, { 489, 65 },
    { 523, 65 }, { 556, 65 }, { 589, 65 },
};
static const tk_feature_t BOLT_FEATURES[] = {
    { TK_F_ITEMS, 130, 131, -19, 19 },
    { TK_F_BOOST, 350, 376, -22, -8 },
    { TK_F_SEEDS, 400, 470, 6, 6 },
    { TK_F_SAND, 520, 640, 26, 41 },
    { TK_F_RAMP, 820, 842, -22, -2 },
    { TK_F_RAMP, 968, 990, 2, 22 },
    { TK_F_RAMP, 1112, 1134, -22, -2 },
    { TK_F_ITEMS, 1255, 1256, -19, 19 },
    { TK_F_SAND, 1310, 1450, -41, -26 },
    { TK_F_SAND, 1515, 1630, 26, 41 },
    { TK_F_BOOST, 1665, 1691, -10, 10 },
    { TK_F_SEEDS, 1690, 1750, 0, 0 },
    { TK_F_SAND, 1775, 1870, -41, -26 },
    { TK_F_ITEMS, 1925, 1926, -19, 19 },
    { TK_F_ARCH, 1960, 2340, 0, 0 },
    { TK_F_BOOST, 2010, 2036, -22, -8 },
    { TK_F_SEEDS, 2090, 2170, 8, 8 },
};
static const tk_decor_t BOLT_MARKS[] = {
    { 960, 955, TK_D_MARK }, { 50, 60, TK_D_MARK }, { 50, 960, TK_D_MARK },
    { 760, 900, TK_D_MARK2 }, { 460, 400, TK_D_MARK }, { 950, 730, TK_D_MARK2 },
    { 590, 930, TK_D_MARK2 }, { 580, 250, TK_D_MARK2 }, { 190, 760, TK_D_MARK },
    { 60, 250, TK_D_MARK2 }, { 970, 310, TK_D_MARK2 },
};
const tk_def_t TK_BOLT = {
    .name = "BOLT AVENUE", .pts = BOLT_PTS, .n_pts = sizeof BOLT_PTS / sizeof BOLT_PTS[0],
    .half_w = 26, .verge = 15,
    .features = BOLT_FEATURES, .n_features = sizeof BOLT_FEATURES / sizeof BOLT_FEATURES[0],
    .laps = 3, .theme = TK_THEME_NEON, .rules = 1,
    .marks = BOLT_MARKS, .n_marks = sizeof BOLT_MARKS / sizeof BOLT_MARKS[0],
};

/* Lava Ford: tight and broken, down one side of the hollow and up the other. Between them the road steps aside for a
 * stream of lava; the plate just before it says straight on, through it. */
static const tk_pt_t FORD_PTS[] = {
    { 407, 85 }, { 458, 85 }, { 508, 85 }, { 558, 85 }, { 609, 85 }, { 659, 85 }, { 709, 85 },
    { 759, 85 }, { 810, 85 }, { 860, 85 }, { 907, 101 }, { 933, 143 }, { 935, 193 }, { 935, 243 },
    { 928, 293 }, { 890, 323 }, { 845, 346 }, { 808, 378 }, { 806, 427 }, { 838, 466 }, { 874, 501 },
    { 910, 536 }, { 932, 579 }, { 927, 629 }, { 921, 679 }, { 915, 729 }, { 909, 779 }, { 903, 829 },
    { 897, 879 }, { 870, 921 }, { 823, 935 }, { 773, 935 }, { 723, 935 }, { 673, 933 }, { 636, 900 },
    { 602, 865 }, { 552, 861 }, { 502, 865 }, { 468, 900 }, { 432, 933 }, { 381, 935 }, { 331, 935 },
    { 281, 935 }, { 231, 935 }, { 180, 935 }, { 130, 932 }, { 95, 898 }, { 90, 849 }, { 90, 798 },
    { 90, 748 }, { 90, 698 }, { 95, 648 }, { 130, 613 }, { 172, 585 }, { 214, 558 }, { 251, 525 },
    { 256, 476 }, { 241, 429 }, { 226, 381 }, { 208, 334 }, { 168, 303 }, { 126, 276 }, { 90, 242 },
    { 85, 193 }, { 85, 142 }, { 109, 99 }, { 156, 85 }, { 206, 85 }, { 257, 85 }, { 307, 85 },
    { 357, 85 },
};
static const tk_feature_t FORD_FEATURES[] = {
    { TK_F_ITEMS, 150, 151, -12, 12 },
    { TK_F_RAMP, 60, 88, 2, 16 },
    { TK_F_BOOST, 300, 326, -15, -3 },
    { TK_F_SEEDS, 560, 640, 0, 0 },
    { TK_F_SAND, 830, 915, 18, 30 },
    { TK_F_ITEMS, 980, 981, -12, 12 },
    { TK_F_RAMP, 1150, 1178, -8, 8 },
    { TK_F_SAND, 1400, 1480, -30, -18 },
    { TK_F_BOOST, 1545, 1571, -9, 9 },
    { TK_F_SEEDS, 1770, 1830, 0, 0 },
    { TK_F_ITEMS, 2060, 2061, -12, 12 },
    { TK_F_SAND, 2250, 2330, -30, -18 },
    { TK_F_RAMP, 2345, 2373, -8, 8 },
    { TK_F_SEEDS, 2620, 2680, 6, 6 },
    { TK_F_ARCH, 2770, 2950, 0, 0 },
    { TK_F_SAND, 2960, 3040, 18, 30 },
    { TK_F_BOOST, 2880, 2906, -8, 8 },
    { TK_F_SAND, 3100, 3160, -30, -18 },
    { TK_F_ITEMS, 3360, 3361, -12, 12 },
    { TK_F_SEEDS, 3390, 3460, 0, 0 },
};
static const tk_decor_t FORD_MARKS[] = {
    { 500, 360, TK_D_MARK }, { 40, 450, TK_D_MARK2 }, { 552, 800, TK_D_MARK2 },
    { 250, 760, TK_D_MARK }, { 700, 300, TK_D_MARK2 }, { 330, 280, TK_D_MARK2 },
    { 380, 520, TK_D_MARK2 }, { 700, 560, TK_D_MARK2 }, { 780, 760, TK_D_MARK },
    { 945, 405, TK_D_MARK2 },
};
static const tk_pt_t FORD_CUT[] = { {700, 935}, {545, 935}, {385, 935} };
const tk_def_t TK_FORD = {
    .name = "LAVA FORD", .pts = FORD_PTS, .n_pts = sizeof FORD_PTS / sizeof FORD_PTS[0],
    .half_w = 18, .verge = 12,
    .features = FORD_FEATURES, .n_features = sizeof FORD_FEATURES / sizeof FORD_FEATURES[0],
    .lake = {560, 650}, .lake_r = {110, 70},
    .cut = FORD_CUT, .n_cut = sizeof FORD_CUT / sizeof FORD_CUT[0],
    .laps = 3, .theme = TK_THEME_VOLCANO, .rules = 1,
    .marks = FORD_MARKS, .n_marks = sizeof FORD_MARKS / sizeof FORD_MARKS[0],
};

/* Jelly Bay: a fish in outline, long sweeps round its body and a flick round each end of its tail. Jellyfish drift from side
 * to side over the road (TK_F_CROSS): wait for the gap or be spun. */
static const tk_pt_t JELLY_PTS[] = {
    { 500, 845 }, { 463, 845 }, { 427, 845 }, { 391, 845 }, { 355, 845 }, { 319, 845 }, { 283, 840 },
    { 250, 827 }, { 221, 805 }, { 199, 777 }, { 181, 745 }, { 164, 713 }, { 147, 681 }, { 130, 649 },
    { 113, 617 }, { 96, 585 }, { 84, 551 }, { 78, 516 }, { 79, 480 }, { 87, 444 }, { 101, 411 },
    { 120, 380 }, { 138, 349 }, { 156, 317 }, { 174, 286 }, { 192, 255 }, { 211, 224 }, { 236, 197 },
    { 265, 177 }, { 298, 162 }, { 334, 156 }, { 370, 155 }, { 406, 155 }, { 442, 155 }, { 478, 155 },
    { 515, 155 }, { 551, 155 }, { 587, 155 }, { 623, 155 }, { 659, 155 }, { 695, 161 }, { 725, 180 },
    { 747, 209 }, { 758, 243 }, { 777, 273 }, { 811, 282 }, { 843, 267 }, { 858, 235 }, { 878, 205 },
    { 913, 197 }, { 945, 213 }, { 962, 244 }, { 957, 279 }, { 948, 314 }, { 939, 349 }, { 930, 384 },
    { 921, 419 }, { 912, 454 }, { 903, 489 }, { 907, 525 }, { 916, 560 }, { 925, 595 }, { 934, 630 },
    { 943, 665 }, { 952, 700 }, { 961, 735 }, { 958, 770 }, { 932, 795 }, { 898, 803 }, { 867, 784 },
    { 854, 751 }, { 831, 724 }, { 796, 718 }, { 766, 738 }, { 754, 771 }, { 739, 804 }, { 714, 829 },
    { 680, 843 }, { 644, 845 }, { 608, 845 }, { 572, 845 }, { 536, 845 },
};
static const tk_feature_t JELLY_FEATURES[] = {
    { TK_F_ITEMS, 150, 151, -16, 16 },
    { TK_F_RAMP, 44, 72, 2, 18 },
    { TK_F_CROSS, 430, 431, -15, 15 },
    { TK_F_BOOST, 500, 526, -18, -5 },
    { TK_F_SEEDS, 600, 680, 0, 0 },
    { TK_F_CROSS, 840, 841, -15, 15 },
    { TK_F_BOOST, 900, 926, 4, 17 },
    { TK_F_ITEMS, 1080, 1081, -16, 16 },
    { TK_F_RAMP, 1130, 1158, -9, 9 },
    { TK_F_CROSS, 1370, 1371, -15, 15 },
    { TK_F_SAND, 1570, 1680, 22, 37 },
    { TK_F_SAND, 1720, 1850, -37, -22 },
    { TK_F_SEEDS, 1900, 1970, -6, -6 },
    { TK_F_CROSS, 2040, 2041, -15, 15 },
    { TK_F_ITEMS, 2170, 2171, -16, 16 },
    { TK_F_BOOST, 2280, 2306, -9, 9 },
    { TK_F_SAND, 2370, 2500, -37, -22 },
    { TK_F_ARCH, 2780, 2920, 0, 0 },
    { TK_F_SEEDS, 2790, 2860, 0, 0 },
};
static const tk_decor_t JELLY_MARKS[] = {
    { 500, 520, TK_D_MARK }, { 45, 45, TK_D_MARK2 }, { 45, 940, TK_D_MARK2 },
    { 700, 500, TK_D_MARK2 }, { 400, 340, TK_D_MARK2 }, { 820, 45, TK_D_MARK },
    { 820, 960, TK_D_MARK }, { 580, 700, TK_D_MARK2 }, { 45, 220, TK_D_MARK2 },
    { 300, 620, TK_D_MARK2 },
};
const tk_def_t TK_JELLY = {
    .name = "JELLY BAY", .pts = JELLY_PTS, .n_pts = sizeof JELLY_PTS / sizeof JELLY_PTS[0],
    .half_w = 22, .verge = 15,
    .features = JELLY_FEATURES, .n_features = sizeof JELLY_FEATURES / sizeof JELLY_FEATURES[0],
    .lake = {330, 520}, .lake_r = {80, 60},
    .laps = 3, .theme = TK_THEME_SEA, .rules = 1,
    .marks = JELLY_MARKS, .n_marks = sizeof JELLY_MARKS / sizeof JELLY_MARKS[0],
};

/* By index for ever: the records and the ghosts are filed under it. The cups (copas.c) order them. */
const tk_def_t *const TK_ALL[TK_CIRCUITS] = {
    &TK_KODY_CIRCUIT, &TK_KODY_BEACH, &TK_KODY_SNOW, &TK_ACORN, &TK_SEEDF, &TK_DUSTY,
    &TK_FIREFLY, &TK_SUNROW, &TK_CORAL, &TK_MESA, &TK_HAZEL, &TK_LANTERN,
    &TK_FROST, &TK_PIER, &TK_CHESTNUT, &TK_COPPER, &TK_COMET, &TK_GOLDEN,
    &TK_GLACIER, &TK_RIPTIDE, &TK_DEVIL, &TK_OAKEN, &TK_STAR, &TK_KODEK,
    &TK_INSIDE, &TK_NEON, &TK_EMBER, &TK_SUNKEN, &TK_COIL, &TK_BOLT, &TK_FORD, &TK_JELLY,
};
