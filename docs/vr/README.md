# TMC VR — a voxel port of The Legend of Zelda: The Minish Cap

A reconstruction/3D research fork of [Project Picori](https://github.com/999sian/tmc)
for *The Legend of Zelda: The Minish Cap*. It captures game-owned room and
entity state, develops reusable tile/object geometry, and exports offline
meshes for inspection.

**Current status:** the `vr` branch has a tile/object/template-oriented
reconstruction pipeline and a game-neutral textured surface-mesh primitive
in `tools/vox/mesh.py`. The in-game 3D renderer and VR runtime are **not
implemented**; offline mesh output and ROM-free geometry tests do not make
this a playable 3D/VR port. The original capture/fitting notes below include
historical paths and assumptions; the current reconstruction method is
[the tile/object reassessment](12-reassessment.md), and the cross-project
boundary is [the shared geometry contract](15-shared-geometry-core.md).

## Current reconstruction method

The current method treats **reusable tiles and objects/templates**, not
independent picture pixels, as the units that receive geometry and review.
Tile identity includes its tileset fingerprint, layer, and metatile; object
groups and templates use stable identities so corrections carry across every
placement. Twinrova supplies its own Oracle source adapter and game semantics;
the Minish Cap tile, collision, and projection rules are not shared.

The shared object-presentation contract in `tools/vox/object_model.py`
is the next layer above those adapter-owned results. It requires durable
adapter-namespaced object IDs and keeps the scene master toggle, object opt-in,
base mesh ref, optional relief mesh ref, and named profile separate from game
semantics. Relief remains unavailable unless a derived asset has actually
been generated; requests without one select the base mesh and report
unavailable. See [15 — Shared geometry base](15-shared-geometry-core.md).

The production mesh boundary is deliberately narrower than the reconstruction
pipeline. `tools/vox/mesh.py` converts adapter-produced base-height/rise
fields into textured quads with independent world and picture origins. It
does not classify tiles, interpret collision, group objects, solve heights,
or choose a camera. The original-camera match is a projection constraint;
world-space checks and fixed turned views are separate geometry gates.

## The rule that shapes everything

**No ROM asset is ever distributed.** Not a tile, not a palette, not a
fitted mesh made from one. Every model this project renders is generated on
the user's own machine from the user's own legally obtained ROM, and the
pipeline must stay replicable against a fresh one.

That is why this repository contains *fitters* rather than models. A room
dump, a decoded tile, a fitted `.obj` and a harvested sprite frame are all
derived works; they live in a local cache and are excluded in `.gitignore`.
What is committed is the code that regenerates them, plus manifests that
record only coordinates and material indices.

## How geometry is reconstructed

1. **Identify reusable source units.** A tile key includes the area's
   tileset fingerprint, layer, and metatile identity. The catalogue records
   its uses and an initial semantic class without collapsing visually similar
   tiles from different source contexts.
2. **Identify stable objects and templates.** Repeated tiles are grouped into
   things such as trees, hedges, houses, pillars, and furniture. Reviews attach
   to stable tile/template identities so a correction applies at every
   placement, not only one room crop.
3. **Solve geometry from multiple evidence sources.** Shading, outlines,
   collision/action data, room levels, and repeated placements provide
   separate evidence. Measured facts, source-backed rules, derived heights,
   hand-authored overrides, and hypotheses remain distinguishable.
4. **Build and validate whole structures.** The assembler produces coherent
   object and room geometry. Checks must be able to fail on floating or buried
   objects, invalid levels, incorrect water/void behavior, and broken stairs
   or connected structures. Matching the original camera is necessary but not
   sufficient; fixed turned views are a separate acceptance check.
5. **Mesh the accepted surfaces.** `tools/vox/mesh.py` converts solved
   base-height/rise fields into textured quads. It does not perform the
   semantic classification, object grouping, collision interpretation, height
   solve, or camera calibration.

The method and the verified state of its implementation are maintained in
[12 — Reassessment](12-reassessment.md). Earlier pixel-column and rule-patching
approaches remain documented as historical failure analysis, not the current
reconstruction contract.

## What this fork adds

> **Tool inventory note:** this table spans the earlier capture/export path and
> tools retained during the transition. For current reconstruction semantics,
> `tools/vox/` and [12 — Reassessment](12-reassessment.md) take precedence over
> the older pixel/cell-based utilities listed below.

| Area | Files | What it does |
|---|---|---|
| Design and guides | `docs/vr/01-blueprint.md` … `04-asset-pipeline.md`, `05-rom-and-harvest.md`, `06-camera-and-depth.md`, `07-room-captures.md`, `08-tilevox-audit.md`, `09-sprints.md`, `10-vox-remake.md`, `11-upstream-0.9.6.md`, `12-reassessment.md`, `13-four-swords-reference.md`, `14-projection-regressions.md`, `15-shared-geometry-core.md`, `ERRATA-brainstorm.md` | Where to hook the engine, the phased plan, the stabilised camera and scale presets, the asset rule, how depth and height are read out of the drawings, the defects found in the earlier design drafts, and an audit of the tile stage's rules with the method that should replace them, the current tile/region reassessment, comparative rendering/testing guidance from Four Swords From the Past, ROM-free projection regression checks, and the shared geometry/relief contract for Picori and Twinrova. |
| Room capture | `port/port_repro_roomcap.c` (`TMC_VR` blocks), `tools/apply_roomcap_hook.py`, `tools/check_hook.py` | Picori's headless room-capture harness, extended to write `.tmcr` room dumps, step Link's sprite frames, and boot at a chosen story state. |
| Runtime modules | `port/vr/` | `vr_world` snapshots `gMapTop`/`gMapBottom`, entities, palettes and BG VRAM, and writes `.tmcr` v4. `vr_anchor` is the camera anchor with tabletop, diorama and life scales. `vr_interp` interpolates entities (Link included) between game ticks. `vr_greedy_mesh` builds meshes from voxel grids. `vr_spritedump` rasterises sprite frames. `vr_debug_panel` is an ImGui panel that drives them all. |
| Harvest | `tools/harvest_rooms.py`, `harvest_states.sh`, `harvest_night.sh` | Warp to each of the game's 842 rooms in turn and dump it, optionally at each story state (0–6 dungeons cleared). |
| Decode and analysis | `tools/room_explore.py`, `extract_art.py`, `verify_art.py`, `shading.py`, `tilehints.py`, `survey_tiles.py`, `surfaces.py` (+ `gen_surfaces.py`, `surfaces_table.py`), `viewangle.py`, `decomp_labels.py`, `entity_catalogue.py` | Read dumps, rebuild the art, separate shading from colour, classify cells from the game's own collision and action tables, and name entities from the decomp headers. |
| Geometry and reusable objects | `tools/vox/tiles.py`, `objects.py`, `assemble.py`, `levels.py`, `mesh.py`, `object_model.py` | Build a tile catalogue with stable tileset/layer/metatile keys, bind and classify reusable objects/templates, assemble accepted shapes and levels, convert solved height/rise fields into textured quads, then describe stable object instances through the shared schema-v1 base/relief presentation model. The latter selects prebuilt asset references only; it does not generate relief or turn per-run segmentation labels into durable IDs. |
| Legacy cell classification | `tools/tileid.py` | Earlier cell-level classifier retained for the original tilevox path. It is not the current reusable tile/object identity model; use `tools/vox/tiles.py` and [12 — Reassessment](12-reassessment.md) for that direction. |
| Legacy cell review | `tools/tile_review.py`, `vr/tiles/overrides.txt` | Earlier per-room/cell override workflow for `tileid.py`/`tilevox.py`. Current reusable corrections belong to stable tile and template review identities in `tools/vox/`; see [12 — Reassessment](12-reassessment.md). |
| Legacy per-area catalogue | `tools/tile_catalog.py` | Earlier per-area inventory retained for comparison. The current catalogue and stable tile identity work is in `tools/vox/tiles.py`; ROM-derived contact sheets remain local. |
| Experimental shape presets | `tools/voxel_shapes.py`, `assets/voxel_shapes.json` (where present) | Legacy collision-based shape hints and per-area overrides for the experimental viewport. These are not a production renderer or the current source of truth for reconstruction geometry; the in-game 3D/VR renderer remains unimplemented. |
| Room captures | `tools/room_capture.py`, `port/port_repro_roomcap.c` | Rooms as the running game shows them, sprites and all. One game session tours every view of the rooms asked for (`TMC_ROOMCAP_TOUR`), clean (the game's own HUD hide flags, Link not drawn, dialogue advanced), each capture placed where the game's camera was; the tool assembles each room, leaving out what moves and the cloud shadows, and marks what sprites draw. Writes `vr/captures/` (ignored). `tilevox.py` builds from it where it exists. The process: [07-room-captures.md](07-room-captures.md). |
| Fitting | `tools/shapefit.py`, `mk_manifests.py`, `verify_fits.py`, `hull_carve.py`, `fit_link.py` | Turn drawn objects into solids (chests, torches, boulders, stumps, trees, lotus, buildings, stairs), check their sizes, and carve sprite hulls. |
| Manifests | `vr/objects/*.scene`, `vr/world/*.txt` | Coordinates, material indices and authored heights only. No art. |
| Drivers | `tools/rebuild_all.sh`, `tools/voxelate_all.sh` | Run objects, rooms and whole areas end to end. |
| Checks | `tools/tests/test_vox_projection.py`, `tools/tests/test_vox_mesh_contract.py`, and the project review tools | ROM-free camera/mesh conformance is covered by CI; real-room geometry still requires local source-derived review from the original and turned views. The shared mesh assertions are mirrored in Twinrova. |
| Viewers | `tools/flat-viewer.html`, `tools/world-viewer.html` | Browser-based inspection of local `.tmcr` dumps and generated `.obj` meshes. These viewers are not an in-game renderer and do not prove runtime or VR integration. |
| Build | `xmake-vr.lua`, `requirements.txt` | The `vr` option and the Python dependencies. |

## Setup

```sh
git clone -b vr https://github.com/HelaFaye/tmc.git
cd tmc
git submodule update --init libs/VirtuaAPU
```

Do not clone with `--recurse-submodules`: `libs/tmc-Android-Experimental`
and `libs/tmc-Modern-Launcher` are private upstream repositories that git
cannot fetch, and the build treats both as optional. `libs/VirtuaAPU` is
the only one the build needs (`build.py` also initialises it for you).

```sh
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt      # numpy, Pillow
```

The scripts use `.venv/bin/python` automatically when it exists.

Capture needs a `tmc_pc` built with the `vr` option and the repro harness.
`xmake.lua` includes `xmake-vr.lua` (the option), and with `--vr=y` the
`tmc_pc` target defines `TMC_VR` and compiles the `port/vr` modules.
`port_draw.c` exposes the sprite size table (`Port_GetSizeTable`) that
`vr_spritedump.c` links against. (The `TMC_VR BLOCK` inside `xmake-vr.lua`
is the later OpenXR/Vulkan build and needs files that do not exist yet.)

```sh
xmake f -y --game_version=USA --repro_harness=y --vr=y
xmake build -y tmc_pc
python3 tools/apply_roomcap_hook.py --check    # the TMC_VR hook is present
```

A headless run (`SDL_VIDEODRIVER=dummy`) quits on SIGTERM or SIGINT without
the save-before-quit dialog, which nobody could answer there.

That is enough for capture. The live ImGui panel (collision grid, entity
table, anchor controls) also needs `VrDebug_Tick()` called once per tick and
`VrDebug_DrawPanel()` called from the ImGui overlay; the exact call sites are
listed at the top of `port/vr/vr_debug_panel.cpp`.

> **Legacy capture/mesh recipe:** The commands and output layout in this
> section document the existing ROM capture/export path. They do not replace
> the current tile/object/template reconstruction contract in
> [12 — Reassessment](12-reassessment.md), nor do they imply a playable renderer.

## Pipeline

```
roomcap hook ──▶ room dumps (.tmcr) ──▶ manifests (.scene) ──▶ meshes (.obj)
 port_repro_       harvest_rooms.py      mk_manifests.py        shapefit.py scene
 roomcap.c         harvest_states.sh                            room_explore.py voxel / worldgen
```

Step 1 needs your ROM, a staged game and a build with the capture code;
**[05-rom-and-harvest.md](05-rom-and-harvest.md)** walks through all of it,
including checking the ROM, a one-area trial run and troubleshooting.

```sh
# 1. Capture every room.
python3 tools/harvest_rooms.py --out vrdump --jobs 8
#    or every story state, into states/p0 .. states/p6:
bash tools/harvest_states.sh

# 2. Fit and mesh everything. Resumable; FORCE=1 rebuilds; JOBS sets how
#    many rooms build at once (default: all CPUs).
bash tools/voxelate_all.sh

# 3. Prove the output is reproducible (runs the generator twice, compares
#    every byte; --break must make it fail).
python3 tools/verify_repro.py vrdump --area 3
```

`voxelate_all.sh` takes its dumps from the first non-empty of `states/p0`,
`night/vrdump` and `vrdump` (override with `TMC_ROOMS`), and writes:

| Output | From |
|---|---|
| `objects/*.scene`, `geom/<class>.obj` | `rebuild_all.sh`: manifests, a size check, then `shapefit.py scene` |
| `geom/rooms/room_AA_RR.obj` | `room_explore.py voxel`, one per room |
| `geom/world/area_N/area_NN.{obj,mtl,png}` | `room_explore.py worldgen --texture --albedo`, one per area |
| `geom/tiles/area_NN/tiles.{obj,png}`, `placements.txt`, `stairs.txt`, `room_AA_RR.{obj,png}` | `tilevox.py --merge`: the area's tile library and atlas, which tile every cell uses and at what height, every flight of steps and the landings it joins, and each room assembled (`TILES_MERGE=0` skips the assembled rooms, 1.8 GB for the whole game) |

Every output is derived from your ROM and is gitignored.

### Capture variables

The roomcap harness is driven by environment variables; `harvest_rooms.py`
sets the first four for you.

| Variable | Meaning |
|---|---|
| `TMC_ROOMCAP=1` | enable the harness |
| `TMC_ROOMCAP_WARP=area,room,x,y,layer` | where to warp after boot |
| `TMC_ROOMCAP_SETTLE=n` | frames to wait after the warp |
| `TMC_ROOMCAP_TMCR=<dir>` | write `room_AA_RR.tmcr` there and exit (exit 6 if the warp landed in another room) |
| `TMC_ROOMCAP_PROGRESS=0..6` | dungeons cleared before boot; any value sets `TABIDACHI`, so Hyrule Town loads instead of Festival Town |
| `TMC_ROOMCAP_SPRITES=first,last[,dirmask]`, `TMC_ROOMCAP_SPRITEDIR=<dir>` | step Link through a frame range and dump each frame as PNG + JSON |

The `.tmcr` format is documented at the top of `port/vr/vr_world.c`.

## Credits

### Upstream and prerequisites

| Project | What it provides | Licence |
|---|---|---|
| [Project Picori](https://github.com/999sian/tmc) (999sian) | The PC port this forks: SDL3 platform layer, the vendored software PPU in `port/ppu`, save handling, build system | GPL-3.0 |
| [zeldaret/tmc](https://github.com/zeldaret/tmc) | The decompilation everything rests on. This fork also reads its **labels** directly — `include/tiles.h` and `include/player.h` give the surface and collision tables that `tools/gen_surfaces.py` regenerates, and `src/playerHitbox.c` gives Link's 6×6 footprint | see project |
| [SDL3](https://www.libsdl.org/) | Windowing, input, audio output | Zlib |
| [agbplay](https://github.com/ipatix/agbplay) | GBA audio engine used by the port | see project |

See `THIRD-PARTY-LICENSES.md` for the full upstream list.

### Tools used to build the voxel layer

- **NumPy** and **Pillow** — all tile analysis, silhouette measurement and
  image work.
- **xmake** — build system, inherited from Picori (`tmc_pc` is the target;
  running `xmake run` with no target builds `agb2mid` instead).

### Authors

- **[HelaFaye](https://github.com/HelaFaye)** — project direction, reference
  material, and the observations that most of this is built on: that chest
  lids are horizontal planks over a flat body, that flames are teardrops with
  single or forked tips, that rocks need rounding only at the base to read as
  movable, that trees are tall and conical, that lotus petals each come to
  their own point, and that anything outlined in black is showing an oblique
  angle transition. Also every correction that sent a wrong approach back to
  the drawing board.

## What is not finished

Kept here because a README that only lists successes is misleading.

> The limitations below include observations from earlier capture and fitting
> passes. Recheck counts and tool behavior against the current branch before
> treating them as current measurements. The absence of an in-game 3D/VR
> renderer remains a current limitation.

**Pipeline and build**

- **The VR debug panel is not hooked up.** `--vr=y` builds the capture code,
  but `VrDebug_Tick` (in `port_bios.c`) and `VrDebug_DrawPanel` (in
  `port_imgui_menu.cpp`) are not called yet, so the live ImGui panel never
  shows.
- **Two capture modes were lost in a hook revision.** `harvest_night.sh`
  sets `TMC_ROOMCAP_SPRITERANGE` (every sprite's animation frames) and
  `harvest_rooms.py --entsheet` sets `TMC_ROOMCAP_ENTSHEET` (per-entity
  sheets for `entity_catalogue.py`). The current hook reads neither, so both
  produce nothing.
- **About a third of rooms fail to capture.** The last full state-0 sweep
  captured 562 of 842 rooms; 278 failed.
- **No renderer.** No Vulkan device, OpenXR session or in-game 3D view
  exists yet; `01-blueprint.md` and `02-implementation-plan.md` lay out
  that work.

**Shapes**


- **Link is not built.** `tools/fit_link.py` is written and its carve is
  unit-tested, but it has never seen his sprites — they come from the ROM
  extraction step and were not available. It refuses to build rather than
  invent him.
- **Trees are not auto-detected.** They have no tile type, and three
  colour-based attempts returned 936, 316 and 63 candidates that were mostly
  dungeon floors, lily pads and a bed. Tree fitting is opt-in until identity
  can be resolved per area.
- **Building detection is unreliable.** A "bright top, dark bottom" test
  returns desert dunes and pits; it should be rebuilt on surface data.
- **5,511 cells disagree** between the two pit bytes across 561 rooms. Ledges
  and bridge decks explain some of it; that has not been verified to explain
  all of it.

## Licence

GPL-3.0, inherited from Project Picori. See `LICENSE`.
