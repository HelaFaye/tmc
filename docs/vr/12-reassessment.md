# 12 — Reassessment: build from tiles, not pixels

## What was done

`tools/vox` solves one height per drawn pixel from its shading and the
collision under it, then adds rules per failure: steps, cliffs, awnings,
slate walls, overhead arches, roofs, slabs and decks. It was checked by:
- the match from the game's camera;
- turned views of seven reference crops, judged by eye.

## What it produced

On whole rooms (the first voxel review round, 18 early-game rooms):
- the river stood up as walls;
- the castle garden's hedges stood up as sheets as long as the hedges;
- tree lines at room edges became vertical walls of canopy, and canopies
  became fins and blades;
- a castle hall's upper floor became a hump.

Each fix moved the fault somewhere else (hedges against trees). The crops
had looked right because their edges cut the shapes the rules depend on.

## Why

1. **The main check could not fail.** Any heights reproduce the drawing
   from the game's camera; the method is built that way. The match
   measures nothing about shape.
2. **Shape was solved per pixel column, not per thing.** Nothing knows
   what a tree or a hedge is, or how tall one stands. Columns are solved
   apart, which is what makes fins, blades and sheets.
3. **Rules depend on context that should not matter:** the size of a
   connected shape, the share of its columns resting on something, where
   a crop ends.
4. **The game's structure was ignored.** Rooms are 16 px tiles, reused:
   the 18 early-game rooms have 25,759 cells and 4,154 distinct drawn
   cells (both layers); 500 of them cover 69% of the cells.
5. **Reviews did not carry.** They were on per-room boxes whose ids change
   with every run; a correction fixed one box once.

## The method from here

1. **Tiles are the unit.** Each distinct tile (keyed by the game's
   tileset and tile indices, both layers, with its collision) gets one
   voxel model: a 16 x 16 height map of a known kind (flat, wall face,
   step, hedge box, tree crown part, roof part, water), with parameters.
   An automatic first guess, then review.
2. **Templates for things of several tiles.** A tree, each house style
   and the gate are defined once from their tiles; every copy uses them.
3. **Rooms are assembled** from their tiles and the collision levels
   (`tilevox.stair_levels`, ledges). No per-room rules.
4. **The review page reviews tiles and templates,** most frequent first,
   each shown everywhere it occurs. Right or wrong, then notes; a fix
   applies everywhere.
5. **Checks that can fail:** nothing floats, no face stands taller than it
   is drawn, water and floors are flat, templates agree across copies, and
   a small hand-checked set of tile heights is the ground truth. The game
   camera's match stays a constraint, not a measure of quality.

Models and labels keyed by tile index are structure (doc 10's asset
rule); the art stays local.

## Kept from the pixel pass

These hold whatever the unit is, and are in the code now:
- water, holes and the undrawn void lie flat at their class height;
- what the overhead layer draws over is never built by the ground pass;
- an arch is gate-sized (192 x 128 px at most);
- a large overhead shape over walkable cells (an upper floor) is a deck;
- a rounded top rises at most as high as it is wide.

## Progress

**1. The tile catalogue** (`tools/vox/tiles.py`). A tile's key is
`<tileset>:<layer>:<metatile>`; `<tileset>` fingerprints the area's
metatile tables, so areas sharing a tileset share tiles. The 18
early-game rooms use 4,094 tiles (2,919 ground, 1,175 overhead) over
34,084 cell layers; the top 500 cover 71% and the top 1,000 82%.

Each tile gets a first-guess kind: floor, water, face, top, foliage,
trunk, prop, deck or void. The guess uses the tile's art (leaf green and
how even it is, bark with vertical grain, banding, a plain fill), the
collision under it, and what lies below it wherever it is used. Whether
foliage is a tree, a bush or a hedge, and whether a group of busy
overhead tiles is a roof or a prop, is for the group's shape to say
(templates), not one tile.

The review page's Tiles mode shows every tile in its context, most used
first, with its kind, how often it is used and where. Right or wrong,
then notes; the review is keyed by the tile, so it applies everywhere.

**2. Things, one label each** (`tools/vox/objects.py`). A room's trees,
houses, hedges and pillars are found from two sources, each strong where
the other is weak:
- *Binding:* two neighbouring tiles belong to one thing when, across every
  dumped room, each is found beside the other there at least half the time.
  A house's tiles travel together; two houses in a stack do not, so they
  part. The statistics are tile indices only (`<dumps>/binding.json`).
- *The art:* trees overlap and share edge tiles, so binding cannot part
  them. A watershed of the picture can. Its seeds are the deepest points
  away from the long dark outlines, grown over what is not floor.

Pieces mostly in one bound group join, unless the group is mostly leaf
green; there they join only across boundaries that are not drawn outlines.

Checked by eye on the 18 early rooms:
- every house in Hyrule Town is one thing, and stacked mushroom houses
  are separate;
- each tree in the fields and along the room edges is its own thing;
- the garden's hedges are one thing per run;
- shallow water, carpets and paths are left out.

Castle rooms split into pillars, windows and rim pieces rather than whole
walls: their tiles are mostly used once or mirrored, so binding has little
to go on. Those pieces get their heights from collision levels anyway.

What was tried and dropped:
- merging by how dark a boundary is: tree-to-tree and roof-piece
  boundaries overlap in darkness;
- grouping by collision value or tile type: whole tree rows and stacked
  houses share both;
- mining fixed multi-tile templates: forests are drawn as overlapping
  crowns, so the templates come out as fragments.

**3. Building things whole** (`tools/vox/assemble.py`). Each thing from
step 2 is built as one shape at one height. Before, each pixel column was
solved apart, which is what made fins and sheets.
- *Crowns and bushes* are one ellipsoid each. It is as wide as drawn, and
  its drawn rows are shared evenly between height and depth. It rests at
  one level: the median of what is under the centre third of its foot.
  Leaf pixels in the floor's colours join the crown they lie in. A crown
  claims all its leaves whatever their tiles' kinds say; nothing else
  (steps, faces) builds them.
- *Hedges* are things thin everywhere (most pixels in a run no wider than
  40 px across or down) and at least 64 px long, whatever turns they take.
  Each run of drawn rows gets a front of one height along the whole hedge
  and a level top behind it, so they lie along the ground.
- *The overhead layer is never stood upright.* It is drawn over the
  actors (roof tops, wall tops, canopy) and is seen from above. A thing's
  overhead part is built one connected patch at a time. A big patch is a
  roof, one rounded cap like a crown; a small one is level at one height.
  A stack of houses is one thing to the statistics (the game never draws
  them apart); the wall between their roofs parts them.
- *Ground hidden under a thing* carries on from the last real floor in
  front of it. It is not raised to its cell's blocked level, and it never
  carries a trunk's or another thing's top. Under each thing it is one
  level, set front to back so a thing behind rests on settled ground.
- *Binding statistics* count a tile at a place once across versions of
  one map (the town on festival day). Copies made the town's stacks look
  bound.

- *Houses* have a body: under a roof the hidden ground is raised to
  where the roof rests (the top of its front wall). Every roof's level is
  taken from the ground before any body is raised, so a house behind
  another rests on the street, not on its neighbour.
- *Only compact, textured roofs are caps* (mushroom caps measure 50-60 in
  luminance spread). A thin overhead patch (a wall's top) follows its wall,
  each column at the median of its neighbours' feet within 16 px. A plain
  even one (a flat roof, spread 27-29) is level at one height.
- *Steps are not found under the overhead layer*: the steps a player
  climbs are drawn on the ground layer, and a castle's wall tops had been
  read as treads.

- *Plateaus are raised.* The collision levels often put a raised
  plateau at the same height as the ground below its cliff. Each cliff
  then stood alone as a wall, with the floor behind it back at the
  bottom: the striped sheets by the river in 03_06. Now a floor area,
  or a stretch of water above a waterfall, is lifted to the top of the
  faces along its south edge, when those are at least a quarter of that
  edge (steps and edge tiles make up the rest). This is repeated three
  times, so a plateau above another rises from the one below.
  - A floor walled in on every side is left at its level: a room's front
    wall has the floor behind it at the door's level (the castle hall).
    This is a weak rule. Outdoors a plateau also meets water or walkable
    ground; neither collision classes, tile types, ledges nor doorways
    told cliffs from walls in these rooms.
- *House bodies have wall colours.* A body is hidden under its roof from
  the game's camera. Seen turned, its sides had taken the roof's dark
  outline pixels. They are now textured from a copy of the picture below
  it, each body in one colour: the median of its front wall.

check() now measures in the world, not from the game's camera, so it can
fail:
- things resting on nothing;
- things buried over a quarter of their width;
- buried edge columns;
- overhead pixels stood upright: a pixel's own surface rising one pixel of
  height per drawn row, for anything built level or by the ground pass;
- the share of crown, roof and hedge pixels in a steep front, for scale (a
  round crown's lower front and a hedge's front band are steep by shape);
- crowns taller than wide;
- uneven visible floors.

| room | resting on nothing | buried > 1/4 | buried columns | overhead upright px |
|---|---|---|---|---|
| 03_01 field | 3 | 26 | 439 | 0 |
| 07_00 garden | 0 | 0 | 74 | 0 |
| 02_00 town | 2 | 40 | 960 | 0 |
| 128_00 castle hall | 0 | 0 | 67 | 0 |

Known faults:
- The town's big flat-roofed building rests at street level: the middle
  of its foot is the entrance recess. Resting every roof on a high
  percentile of its foot instead buried more things everywhere (the
  field's buried columns doubled), so it was dropped.
- Wall tops with towers and battlements step faster than 16 px; the
  town's walls are most of the town's and field's buried columns.
- Stacked houses behind the front one show no wall, so they rest on the
  street with no body.
- The green mushroom roof's tiles were first guessed foliage: it is built
  as a crown. A tile-kind review fixes it.
- The wooden house's pitched roof (spread 38) is built level.

**4. Levels as a player finds them** (`tools/vox/levels.py`). Everywhere
Link walks without taking steps is one level. So the walkable cells are
split into connected areas, cut at flights of steps.
- Down every column, where one area lies behind another across nothing but
  cliff (face rows and the lip at its top), the face rows are how much
  higher the area behind is.
- Along every row, two areas side by side across a fence, posts or a bush
  are level: a player sees across.
- Each pair's measures give a median. The areas are set from the largest,
  along the best-measured pairs. Areas no cliff joins to it (across a
  river) form a group whose lowest area sits at the main group's lowest.
- Water is not measured: a bank's lip is often drawn like a face. It lies
  just below its lowest bank.
- Flat cells in no area (a cliff's lip, a bush, a named thing on a blocked
  cell) take the level of the walkable ground beside them, not the floor
  in front of them. That kept carrying a lower field's level up across the
  cliff.

This replaces doc 12's plateau rule, and the tilevox levels wherever an
area covers a cell.

**5. Object classes from review notes** (`vr/tiles/objects.json`: tile
key, class and the notes that named it; structure only). A class spreads
over the tiles bound to it when they are a small group (up to 16 cells).
- *block* (stump, mushroom, stone, crate, chest, well, hay, potted plant,
  tiny house), *furniture* (table, bed, throne) and *basin*: a lump
  standing on the floor in front of it, half its drawn rows its front and
  half its level top (a thing as deep as it is tall). A basin's rim is at
  most 8 px.
- *decal* (dug dirt, hole, pebbles, tall grass, light on the carpet,
  shallow water, a ladder) and *plank*: flat at the floor.
- *fence* and *banner*: upright from the floor, at most 16 px.
- *wall decor* (windows, crests, stained glass, doorways) and *ornament*:
  stay as they are drawn.
- *stairs top / foot*: hints for the stairs pass only.

Notes on a common floor tile under a sprite (a mushroom, the whirlwind)
name a game object, not the tile; those tiles are not classed.

**6. From the review of the levels** (your notes on the turned views).
- *A fence is not a cliff.* Cells with a named class (fence, posts, a
  stone) between two areas add no height. A fence across a field had made
  the field beyond it 16 px lower.
- *A fence stands where it is drawn.* The grass round its posts is floor;
  before, the whole cell stood up as a green block.
- *Rooms have walls at one height* (the corner notes in 128_00, 128_03 and
  128_04). When a room's main floor (the largest walkable area not
  reaching the room's edge) is walled in, 85% of the cells round it
  blocked, the blocked cells joined to that ring are its walls.
  - Their height is the north wall's face above the main floor.
  - Wall rows rising straight from a floor in front are the face; every
    other wall pixel is the wall's top, level at that height. The side and
    south walls, and the corners, are level.

**7. Furniture, shadows and walls meeting the floor** (notes on 128_04).
- *Shadows are floor.* Pixels of a thing in the floor's hue, darker, are
  its shadow, so the gap under a table shows instead of the table running
  down to the floor.
- *A thing's front is its darker bottom band* (a table's edge and legs, a
  bed's side): upright. Above it the thing is level at the front's height,
  or at half its drawn rows when it has no clear front.
- *Furniture is one piece*, filled row by row between its outermost solid
  pixels, so a runner in the carpet's colour does not cut a table in two.
- The bedroom's sofa, bed, table and stools are classed by the cells they
  cover (`vr/tiles/objects.json`).
- *Walls rise only from the floor inside a room.* The south wall had stood
  up from the ground outside it.
- *Walls meet the ground.* A room's walls get skirts down to the ground on
  their outer sides, where the drawing shows none, in their edge pixel's
  colour (to be replaced by cloned texture).
- *Indoors, floors are level unless steps say otherwise.* In a walled room
  every walkable area is at the main floor's level, and the area at the
  top of a flight is that flight's rise above it (the castle hall's
  galleries and throne). The ground outside the walls (the filler reaching
  the room's edge) is at the floor's level, and wall skirts go down to the
  floor, no lower: the streaks below the castle hall were skirts hanging to
  filler 32 px down.
- *Curved furniture.* When a thing's top, its dithering smoothed out,
  changes brightness steadily down its rows, its shading draws a curve (a
  sofa's seat and back): the top is rounded, rising from the front to a
  crest. A plain top (a table's wood) stays level.
- *A wall behind furniture rises from the floor* like any other inside
  wall; the bed had stood in front of a dark overhang.
- Still open in 128_04: the bed's headboard should stand upright at its
  back, and its two edge posts come out as dark strips.

**8. The review page** (`tools/vox/review.py` writes it; the page itself
lives with the dumps, not in the repository, because it shows the ROM's
art).
- *Live 3D.* Each room's build is written as a compact mesh
  (`tools/vox/export.py`): one strip per run of pixel quads along a row,
  quarter-pixel int16 positions, gzip. Hyrule Town goes from 1.37 million
  quads to 289 thousand, 3.6 MB. The page draws it with WebGL2, with no
  library, so it works offline too (through a local web server:
  `python3 -m http.server` in the page's folder).
- *Fading walls.* Every quad carries a wall flag (upright faces and a
  room's walls, not the furniture against them). The viewer fades walls on
  a toggle and when the camera comes close; the turned views have a
  walls-faded copy. Previews keep the walls by default, so room shapes and
  wall heights can be judged.
- *Free-form notes.* Drag on any room's picture to outline an area and
  write about it; notes show on the picture as pins and boxes. Every view
  has a link (mode, room, spot or area, tile), a "Copy link" button and a
  "Go to" box for links.
- *Offline and summaries.* Without the shared database (a local copy),
  reviews and notes save in the browser. "Export summary" writes every
  review and note, with links and replies, as Markdown and JSON.

## Shared geometry and Twinrova (2026-12-24)

The reusable code boundary is intentionally much smaller than Picori's
reconstruction pipeline:

- Picori owns the canonical `tools/vox/mesh.py` implementation. The reviewed
  source pin is commit
  `c9427e0ac4266cf7944666989dd3587943e4fbe2`, blob
  `f7c8aa9283a95f8bbe58dde815984d2d36584aec`.
- Twinrova vendors an attributed copy at `tools/twinrova/mesh.py`, with the
  GPL-3.0-or-later notice and license retained. A provenance regression locks
  the implementation body to this Picori pin.
- The mirrored tests in
  `tools/tests/test_vox_mesh_contract.py` and
  Twinrova's `tools/twinrova/test_mesh_contract.py` exercise the same
  world/texture-origin and UV contract, back/floor closure, and `open_` mask.
- A second game-neutral operation now defines stable adapter-namespaced
  object identity and default-off relief presentation selection in
  `tools/vox/object_model.py`; Twinrova vendors it at
  `tools/twinrova/object_model.py`. Its schema-v1 manifest and resolver select
  only prebuilt base/relief references. The mirrored tests are
  `tools/tests/test_vox_object_model.py` and
  `tools/twinrova/test_object_model.py`.
- Keep both pairs of mirrored tests synchronized and run both project
  workflows whenever either shared contract changes.

Only the deterministic conversion from an adapter-produced height/rise field
to textured quad geometry is shared. Picori retains its Minish Cap tile keys,
object binding, templates, collision/action interpretation, level solver, GBA
projection, and renderer plans. Twinrova retains its Oracle of Seasons room
and state decoding, graphics/VRAM/palette reconstruction, collision semantics,
object identities, height solve, and independently calibrated GBC projection.
Do not move game-specific labels, constants, parsers, or heuristics across
that boundary.

### Per-object relief is presentation, not reconstruction semantics

The shared schema-v1 presentation model is implemented, but relief geometry
and UI are not. A scene-level master toggle and independent per-stable-object
opt-ins select an already-built relief asset; both default off. A missing
relief asset fails closed to the unchanged base mesh and is reported as
unavailable. The model never mutates geometry, collision, walkability,
room/game state, source measurements, or the original-camera image path.

Picori and Twinrova still need stable adapter-produced object identities and
accepted base geometry before publishing real object-presentation manifests.
Twinrova additionally requires 2D Oracle room-image parity before geometry
work can be accepted. See [15 — Shared geometry base](15-shared-geometry-core.md)
and Twinrova's
[geometry contract](https://github.com/HelaFaye/oracles-disasm/blob/voxel/docs/twinrova/03-shared-geometry-base.md).

