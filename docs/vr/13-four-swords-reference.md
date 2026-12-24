# 13 — Comparative reference: Four Swords From the Past

**Purpose:** record useful engineering lessons from [inputloop/fourSwordsFromThePast](https://github.com/inputloop/fourSwordsFromThePast) for the TMC voxel/3D/VR work. This is a comparative reference, not a port plan or a source of authoritative Minish Cap semantics.

**Reviewed against:** Four Swords From the Past `main` at `e5849ce4ea27d145b512ab373a23b7a675b95b73` (2026-11-10), and this repository's `vr` branch at `f86648dc08cb871b13230ab402330c530477652e` (2026-12-02).

## 1. Why the projects are comparable

Four Swords From the Past adds a 3D display view to a native port of *A Link to the Past*. Its `src/hd3d_world.c` reconstructs scene surfaces from the game's world map, collision classes, and graphics; `src/hd3d.c` separates game-state capture from rendering; and `src/r3d.c` renders textured quads and sprite cards.

TMC is solving a related projection problem but a different reconstruction problem. It must recover coherent volumetric geometry from *The Minish Cap*'s art, metatile structure, collision/action data, and room reuse. Four Swords' scene renderer is therefore useful for cross-checking coordinate conventions and studying runtime presentation, but it does not replace TMC's tile/region/part reconstruction.

## 2. Projection correspondence

The two projects use the same underlying oblique relationship when axes are mapped explicitly:

| Meaning | TMC voxel pipeline | Four Swords renderer |
|---|---|---|
| Horizontal axis | `x` | `x` |
| Depth, increasing south | `depth` | `y` |
| Height, increasing upward | `height` | `z` |
| Original picture row | `depth - height` | `y - z` |
| Recover depth at known height | `row + height` | `picture row + z` |

Use this as an independent review of projection signs, vertex placement, and UV orientation. Do not copy axis names or coordinate conventions without the mapping above. TMC's `docs/vr/06-camera-and-depth.md` remains the authority for Minish Cap's measured projection and its engine-specific offsets.

A match from the original game camera is a **projection constraint**, not proof of correct geometry. Any shape that preserves `row = depth - height` can reproduce that view while being wrong from turned views. Geometry acceptance must continue to use independent checks and multiple viewpoints.

## 3. Transferable engineering patterns

### 3.1 Immutable capture, separate rendering

Four Swords' `src/hd3d.c` has a game-bound capture phase followed by a render phase that runs without game memory. `src/hd3d_world.c` documents the scene as a read-only reconstruction of the game's map, textures, and collision classes.

This is a useful reference for the eventual TMC runtime:
- Capture a complete, versioned snapshot of world layers, entities, palettes, graphics state, and camera data at a defined synchronization point.
- Render only from that snapshot; do not mutate gameplay RAM, the PPU, or live engine state from the renderer.
- Keep capture, offline fitting, mesh inspection, and the future in-game renderer as distinct stages.
- Define explicit fallback behavior when a snapshot or scene is unavailable; do not draw the same pane twice or leave partially captured state visible.

TMC's existing `port/vr/vr_world.c` snapshot path is the project-specific foundation. Extend and test it rather than importing Four Swords' capture implementation.

### 3.2 Collision-aware scene classification

Four Swords assigns scene-cell classes such as ground, pit, low solid, wall, empty, and void from game collision data, then uses those classes to guide geometry. This supports TMC's rule that game collision/action semantics are evidence separate from visual appearance.

For TMC, Minish Cap's own tile/metatile identity, collision and action bytes, layer/priority, room state, and decompilation labels remain authoritative inputs. A visual classifier may propose a shape, but must not redefine a pit, stair, doorway, water surface, or walkable level against the game's semantics.

### 3.3 Camera-dependent visibility

Four Swords uses hinged room-wall panels and cutaway behavior for some third-person views, while its rasterizer also supports faded scenery and depth-tested sprite cards. These are useful presentation patterns to evaluate for TMC's indoor rooms and actor visibility.

They are not reconstruction rules. Keep the underlying TMC scene geometry coherent and stable; make cutaways, fading, or alternate wall presentation camera-dependent rendering choices. Compare any new policy with the existing TMC visibility/fade design in `06-camera-and-depth.md`, and test transitions from multiple camera angles. Never solve an occlusion problem by silently deleting geometry from the reconstructed world.

### 3.4 Sprite presentation as a bounded fallback

Four Swords' `src/hd3d_linkpose.c` asks the original game to draw Link facing the active camera, preserving the game's own animation and equipment, and `src/r3d.h` defines depth-tested camera-facing sprite cards.

This is a useful fallback for TMC frames whose voxel hull cannot be trusted, and a useful comparison for actor pose orientation. It does not validate the TMC visual-hull hypothesis. Continue to test frame correspondence, registration, mirrored directions, disconnected components, occlusion artifacts, and transparent/blended pixels as specified in `02-implementation-plan.md`. Do not assume that a camera-facing card is a completed voxel character.

### 3.5 Renderer implementation details

Read `src/r3d.c` and `src/r3d.h` for concrete examples of:
- near-plane and screen-edge clipping;
- reciprocal-depth buffering and perspective-correct texture interpolation;
- explicit top-left pixel coverage rules to avoid cracks or double-drawn shared edges;
- opaque, decal, blended, faded, and sprite-card ordering;
- separating setup, binning, and independent row-band work.

These are renderer-design references, not a reason to adopt the software rasterizer. TMC's target remains PC 3D first, then VR, with the documented Vulkan 1.1 compatibility requirement and no ray-tracing dependency. Re-express relevant invariants in the chosen GPU pipeline and verify them there.

## 4. Testing lessons to carry into TMC

Four Swords' `docs/LESSONS_LEARNED.md` recommends establishing an oracle before adding a feature, comparing the game's state with 3D on and off, checking exact output at a canonical oblique camera, writing headless scripted regressions, and proving that tests can fail.

Adapt those lessons as separate TMC gates:

1. **Game-state invariance:** once the in-game renderer exists, run identical scripted gameplay with the 3D path enabled and disabled and compare the relevant gameplay state/fingerprints. Rendering must not change simulation results.
2. **Projection parity:** at TMC's measured canonical game-camera pose, compare the rendered scene with the original captured picture. Use exact equality where the pipeline permits it, otherwise define and justify a deterministic tolerance.
3. **Geometry validity:** independently fail on floating or unsupported geometry, invalid ground/collision levels, incorrect water/void behavior, broken connected structures, doorway/stair discontinuity, and inconsistent placements of shared tiles/templates.
4. **Multi-view review:** render the same named reference scenes from the canonical view and fixed turned views. A canonical match cannot waive a turned-view failure.
5. **Reproducibility:** pin ROM identity/hash, region, source revision, tool version, capture inputs, and fitting parameters. Keep ROM-derived images, meshes, and other assets local and gitignored.

Use the existing TMC named reference scenes, regression tests, and local-only visual review workflow. Do not introduce ROM-dependent CI jobs or publish ROM-derived artifacts.

## 5. What not to transplant

- Do not copy Four Swords' SNES-specific world structures, cell sizes, collision tables, camera assumptions, memory layouts, or sprite/OAM handling into TMC.
- Do not replace `docs/vr/12-reassessment.md` or the `tools/vox/` tile/region/height/mesh direction with Four Swords' relief or cell-classification approach.
- Do not treat Four Swords' camera match as geometry ground truth.
- Do not let presentation-only wall panels, sprite cards, or fades become authoritative world geometry.
- Do not replace the planned Vulkan 1.1 path with its software rasterizer, add ray tracing, or move VR ahead of the PC 3D milestone.
- Do not copy code or assets as part of this reference exercise. If a later change proposes adapting code, inspect the exact source file's provenance, applicable license, third-party notices, and TMC's licensing requirements first. The reference repository's top-level MIT license does not override licenses of its bundled components.

## 6. Source map

| Four Swords source | TMC question it can inform |
|---|---|
| [`src/hd3d.c`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/hd3d.c) | Capture/render phase boundary, render fallback, per-pane camera state |
| [`src/hd3d_world.c`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/hd3d_world.c) | Scene reconstruction from world data, collision classes, walls, relief, props |
| [`src/hd3d_linkpose.c`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/hd3d_linkpose.c) | Regenerating a camera-facing actor pose from original game drawing |
| [`src/cam3d.c`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/cam3d.c) | Camera controls, stabilization, first-/third-person transitions |
| [`src/r3d.c`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/r3d.c) and [`src/r3d.h`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/src/r3d.h) | Software rasterization invariants and render-item semantics |
| [`docs/LESSONS_LEARNED.md`](https://github.com/inputloop/fourSwordsFromThePast/blob/main/docs/LESSONS_LEARNED.md) | Oracles, state invariance, scripted tests, prove-red checks |

TMC's current reconstruction authority is `AGENTS.md` and `docs/vr/12-reassessment.md`; the cross-project mesh/relief boundary is `docs/vr/15-shared-geometry-core.md`, and ROM-free projection/mesh checks are documented in `docs/vr/14-projection-regressions.md`. `docs/vr/01-blueprint.md`, `02-implementation-plan.md`, `08-tilevox-audit.md`, `09-sprints.md`, and `10-vox-remake.md` preserve earlier research or proposals and must be read with their status notes. Four Swords remains a comparative reference only: its code, assets, and game-specific semantics are not part of the Picori/Twinrova shared base. Revisit this comparison when either project's architecture changes.
