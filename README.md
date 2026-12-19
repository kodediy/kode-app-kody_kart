# Kody Kart

Kody - the same Kody as Kody Runner and Kodegotchi, in the round - races his five cousins round twenty-four circuits in four cups on the Kode Dot. A kart racer in the style of the 16-bit classics: a Mode 7 track seen from behind the kart, drifts with a mini-turbo, item boxes, seeds for coins, four Grand Prix cups, time trials against your own ghost. The cable stays alive while it runs (the SDK's console).

## Playing

| | |
|---|---|
| **TOP** (held) | the throttle - the Dot's "A" |
| **LEFT / RIGHT** | steer |
| **UP** | hop; held while steering, a **drift** |
| **DOWN** | brake; held when stopped, reverse |
| **BOT** (tap) | use the item |
| **BOT** (hold 1 s) | home to kodeOS, from any screen |
| **touch** | pause (TOP races on, BOT gives up) |

In the menus: the pad chooses, TOP goes, BOT goes back.

The app opens on the **hub**: the four cups as big badges (an acorn, a sunflower, a comet, the Kode trophy), the highlighted one's name under them, and **CREATE** / **JOIN** for a race with friends. A cup opens its screen: **GRAND PRIX** for all six of its circuits, or one of the six (drawn as their track's shape) for a single race; the engine row under them picks 50, 100 or 150cc, or the same as a **TRIAL** for time trials.

- **Drift**: hop and steer, keep UP held. Sparks turn **blue**, then **orange**; let go for a mini-turbo (orange is longer and stronger). Steering into the drift tightens it, against it widens it.
- **Rocket start**: press the throttle just after the **2** of the countdown. From the **3**, the engine floods.
- **Seeds** on the track are the coins: +2 % top speed each, up to 10. A hit costs two.
- **Grass** caps you near half speed, **sand** lower. Hops, turbos and the golden seed ignore the ground.

## Sound

The speaker plays a small chiptune synth: an engine whose pitch and growl follow your speed (it rattles on grass and sand, lifts on a turbo), the tyres' screech while you drift, rising as the sparks go blue and orange, the mini-turbo's whoosh, the countdown beeps and the GO, the rocket start (or the flooded engine's sputter), the item box's roulette and what lands, a peel's plop, an acorn's throw and its bonk, the spin-out, the golden seed's own music while it lasts, the seeds' coin chime, the lap and final-lap jingles, the finish by place, the cup's trophy and the menus' clicks. Several play at once.

It follows kodeOS's volume: the SDK applies the volume and mute kodeOS stored, and at 0 or muted the game opens no stream at all. Outside a race the stream closes after three quiet seconds, so `test component=audio` (speaker into microphone) passes in the menus.

## Items

From the **?** boxes (three or more rows per circuit), after a one-second roulette, weighted by your place - the leader gets things to defend with, the back of the pack things to catch up with:

| Item | Does |
|---|---|
| **Turbo** (a sunflower) | a strong boost |
| **Peel** | dropped behind you; whoever drives over it spins (hop over it) |
| **Acorn** | thrown forward, rolls along the track in its lane, spins the first kart it reaches |
| **Golden seed** | six seconds of star: faster, untouchable, bumps spin others |

The rivals use them too: a turbo on a straight, a peel when someone is right behind, an acorn at whoever is ahead in their lane.

## Modes and circuits

- **Grand Prix**: pick a cup, race its six circuits in turn, 9-6-4-3-2-1 points, the cup's standings and a golden-seed trophy at the end.
- **Single race**: any circuit, from its cup's screen.
- **Time trial**: alone, three turbos, your record's **ghost** racing you (saved per circuit, shown at the engine it was set at).
- **Engines**: 50cc, 100cc, 150cc - everyone's. Kody's engine is the rivals' average (they spread 96-104 % around it), with a rubber band both ways.

Four cups, easiest first, each a mix of grounds and looks; the roads narrow and the bends tighten cup by cup. Every circuit has a pad, rows of boxes on fair stretches, seed rows, sand or leaves outside the fast bends; some have a sand cut.

| Acorn Cup | |
|---|---|
| **Kody Circuit** (park) | the start straight, a long sweeper with sand outside, an S, a hairpin, the dip (a tight U with a sand shortcut across its bottom - worth it with a turbo), the top-left, a wavy run home. A lake in the infield. |
| **Kody Beach** (beach) | a fast top straight, a long right-hander, a chicane, a hairpin by the sea, a dune wiggle with a sand cut across its foot right after a pad, a tight S back up. |
| **Seed Fields** (sunflowers) | a wavy run along the top, an S down the right, the kidney's dip in the bottom with a sand cut across it. |
| **Dusty Trail** (canyon) | round a triangle: a long diagonal climb to the apex, a chicane on the way down. |
| **Firefly Loop** (night) | a D under the lamps: a long straight, a sweeping arc with a kink in it. |
| **Acorn Woods** (woods) | round an acorn: along the cap, a little S under each rim, round the nut to its tip. |

| Sunflower Cup | |
|---|---|
| **Coral Bay** (beach) | out along a spit into the bay and back, two hairpins; a sand cut across the spit's root. |
| **Kody Snow** (snow) | two lobes and ice on the fast bends. |
| **Red Mesa** (canyon) | a stepped mesa: square corners up one side, across the top, down the other. |
| **Lantern Lane** (night) | a town block: square corners, a lane down the middle, two wiggles. |
| **Hazel Hollow** (woods) | a long S up the right, a deep U down into the hollow (a cut across its foot), two esses. |
| **Sunflower Row** (sunflowers) | three long rows through the field joined by hairpins; a cut across the left one. |

| Comet Cup | |
|---|---|
| **Peel Pier** (beach) | out along a narrow pier to a hairpin over the sea, a chicane, an S. |
| **Copper Gulch** (canyon) | a run of tight S-bends through the gulch, red sand on every outside. |
| **Frost Pass** (snow) | an M over two peaks, a hairpin on each, ice on the way down. |
| **Golden Acres** (sunflowers) | two square-cut bays bitten into the field. |
| **Chestnut Rise** (woods) | a paperclip - down, a hairpin, up, a hairpin, down - with a cut across its foot. |
| **Comet Trail** (night) | down the comet's tail to a hairpin, back up, round its head in one long bend. |

| Kode Cup | |
|---|---|
| **Glacier Gate** (snow) | two straights side by side through the gate, a frozen lobe each end, ice. |
| **Riptide Rocks** (beach) | three columns between the rocks: down, up, down, two hairpins, a sand cut across the first one's foot. |
| **Dust Devil** (canyon) | a notch dug into the top (a sand cut across its mouth), then a slalom down the side and another along the bottom. |
| **Oaken Knot** (woods) | a three-leaved knot: round each leaf, a sharp left into the heart between them. |
| **Starfall** (night) | a five-pointed star: a hairpin at every tip, a sharp left at every corner, a sand cut across the top tip. |
| **Kode K** (park) | a K as big as the world: two arms, two hairpins, two notches. |

Records (best race and best lap per circuit, mode and engine; races, wins, podiums) and ghosts are saved with the SDK (`khal_nvs`, namespace `kodykart`). The records from before the cups carry over. Ghosts are ~8 KB each and the Dot's `khal_nvs` is 64 KB shared with kodeOS, so it keeps three: the circuits whose ghosts were raced or beaten most lately.

## Multiplayer

Two to four Dots in the same race, each with its own kart; the free places are rivals. On the hub, **CREATE** on one Dot and **JOIN** on the others (they find it on their own, the same app on each). The room shows who is in; the host chooses a **Grand Prix** of a cup (its six races in turn, for points; it opens on the cup highlighted last) or **one race** on any circuit, and the engine, and **START!** once a friend is in. BOT closes the room, back to the hub. Peels, acorns, boxes, seeds and the golden seed are shared. There is no pause with friends; BOT held still goes home. A friend who leaves is driven home by a rival; if the host leaves, the others are told.

How it works (`main/net.c`, the rules, pure C; `main/kart_net.c`, the link):

- The link is **kd_enlace** (`components/kd_enlace`, the two-Dot games' link): the host raises its own network `KODE-KART-xxxx`, UDP on top, a fast channel and a reliable one, a common clock and the link's RTT.
- The **host runs the race** for everyone at 60 Hz and decides every hit, bump, box, lap and place. Ticks count from a start time on the common clock.
- Every person's input enters the race **D ticks** late, the host's too (D from the slowest guest's RTT and jitter, 2 on a good link): nobody races with a latency advantage. Inputs travel a byte a tick, the last twelve ticks in every packet; an item press is never lost or doubled.
- Each Dot **predicts its own kart**: the host's last word on it, replayed through the inputs the host has not taken yet, with the same `kart_step`. When the host disagrees (a bump, a peel) the difference slides away in about 120 ms. The other karts are shown a jitter-sized buffer behind, interpolated.
- Every frame the host sends each guest a snapshot of at most 240 bytes: its own kart in full, the others compact, the shots, the boxes and seeds.
- Each Dot draws a race with its own kart as racer 0, so the HUD, camera, sounds and buzzes are the single player's.
- Every message carries the wire version (`NET_VERSION`), and inputs their race: the last race's inputs, still in the air, never land in the next. **All the Dots need the same Kody Kart**: a guest of another version stays out of the room (THE HOST HAS ANOTHER KODY KART) and its kart is a rival's.
- A guest silent for 6 s (out of reach, another version) is handed to a rival: the race never waits on it. Out of a race a moment, a guest waits in the room and races the next; the link may give it another number on the way back, and the lobby follows it. The link down for 3 s is THE HOST LEFT.

## Build and install

ESP-IDF **v6.1**. The first build fetches the SDK, pinned at kode-sdk `v0.1.6` in `main/idf_component.yml`, over HTTPS.

```bash
. ~/esp/esp-idf-v6.1/export.sh
idf.py build
kode install build/kody_kart.bin      # over the console on the cable; boots it
```

**Never `idf.py flash`**: it writes over kodeOS's bootloader and partition table. Any reset returns to kodeOS.

`appdata/` holds what the launcher and the marketplace show: `app.json` (the description; the name and category come from `KODE_APP_MANIFEST`), `icon.png` (512 x 512, opaque), `screenshots/` and `store.md` (the marketplace page). Over the cable: `kcli.py appdata put kody_kart appdata --icon-size 64` (kodeOS's `tools/`).

The radio is on (`CONFIG_KODEOS_RADIO`, for multiplayer). A `sdkconfig` left from an older build keeps the old settings: delete it (it is generated, and ignored by git) so `sdkconfig.defaults` applies.

## From the terminal

```bash
kode send 'variable name="summary"'              # race,3/6,2/3,138 = screen,place/racers,lap/laps,speed
kode send 'variable name="screen"'               # hub cup race pause results standings lobby
kode send 'variable_list'                         # every variable and its words
kode send 'function name="race" arg=150cc'        # a single race, now (enum words go without quotes)
kode send 'function name="trial" arg=100cc'       # a time trial, now
kode send 'function name="circuit" arg=8'         # the next one's circuit, 1-24 cup by cup (8: Kody Snow)
kode send 'function name="press" arg=top'         # a button, as if pressed: up down left right top bot
kode send 'function name="multi" arg=host'        # multiplayer: host, join, go, solo (host alone), leave
kode send 'variable name="mp"'                    # room,h0,p03,r7,d2,f12: stage, host+slot, people, rtt, D, fixes
kode send 'function name="autopilot" arg=on'      # the rivals' brain drives Kody: whole races from the cable
kode send 'function name="run_bench" arg=8'      # the benchmark on a circuit, 30 s from the GO; then `variable name="bench"`
kode send 'function name="prof_log" arg=on'       # log fps and the frame's stages every 5 s
```

## Speed

A race paints at close to the panel's 59.4 Hz. The frame's path:

- the sky's panorama (hills, sun, stars, comet) is drawn once a theme and copied by columns, the drifting clouds on top;
- the flip runs on the other core: the `kart_flip` task doubles the finished frame into the back buffer with the GDMA (8-row strips) and posts the flush, while the AO paints the next frame into a second logical one.

The logical frames stay in PSRAM: in internal RAM they leave the radio too little to bring the C5 up. The DMA's strips (26 KB of internal RAM) exist only during a race on one Dot alone; in the menus, the lobby and a race with friends the CPU doubles.

`function name="opt" arg=<bits>` switches them off for a measurement (4 the sky, 8 the DMA, 16 the flip task; 28, all, is the default).

## How it is built

The glass is driven without LVGL: the game paints a logical 205x251 frame, doubles every pixel straight into the panel's back buffer and flips it (`kdrv_display_back_buffer`). It is a game's own canvas, so it does not use kui.

Everything that decides anything is pure C, which the game's host tests (kept with its development, not in this repository) build with sanitizers on:

| File | |
|---|---|
| `track.c`, `circuits.c` | a circuit is a closed Catmull-Rom spline + features (~300 bytes), rasterized at the race's start into a texture, a progress map (laps, places, the rivals' line, WRONG WAY, all without checkpoints) and the decor |
| `copas.c` | the four cups: a name and six circuits each, read through `copas.h` only |
| `kart.c` | one kart: throttle, steering, the drift and its turbo, surfaces, walls |
| `race.c`, `ai.c`, `items.c` | the race (grid, countdown, laps, places, bumps, the rocket start), the rivals' brain, boxes, seeds and items |
| `render.c`, `hud.c`, `font.c`, `screens.c` | Mode 7 ground, sky, billboards and effects; the HUD and minimap; the menus |
| `game.c`, `records.c`, `ghost.c` | the screens' rules and the cup; records; the time trial's ghost |
| `sfx.c`, `sfx_game.c` | the synth (voices, engine, the golden seed's loop, a lock-free queue of effects) and what each moment of the game sounds like |
| `kart_ao.c`, `sound.c`, `console.c` | the adapter: the frame loop, input, sound (a task feeding `sfx.c` to the SDK's audio stream), haptic, LED, saves, the console |

Tools: `tools/gen-sprites.mjs` ray-casts the voxel kart with Kody at the wheel from 16 sides, draws the four cups' badges from shapes, and packs them with the hand-drawn item and decor sprites into `main/sprites_gen.h`.
