# 14 — Projection and turned-view regression checks

## Purpose

The voxel pipeline already has a visual reference corpus in `tools/vox/scenes.py`, a production mesh builder in `tools/vox/mesh.py`, and the independent CPU reference rasterizer in `tools/refcheck.py`. This document records a small **ROM-free numerical regression** that pins their shared coordinate contract without adding ROM-derived golden images.

It is deliberately not a replacement for the room review. A synthetic primitive can prove that the projection and test harness distinguish a level top from an upright front; it cannot prove that a real Minish Cap roof, river, hedge, staircase, or room shell has been reconstructed correctly.

## Test

Run:

```sh
python3 -m unittest discover -s tools/tests -p 'test_vox_*.py' -v
```

The test imports the production `vox.mesh.build` function and the camera/raster functions from `refcheck.py`. It uses only generated numeric geometry and synthetic RGB pixels; it does not load a ROM, capture, texture, mesh, or screenshot from the game.

It currently checks three independent invariants:

1. **Canonical projection basis.** At yaw 0 / pitch 45 with the renderer's `sqrt(2)` vertical scale, horizontal screen position is world X and screen row is exactly `depth - height`.
2. **Mesh and texture placement.** A synthetic flat patch built at non-zero world and texture origins retains its per-pixel world coordinates and texel centers, and the reference rasterizer reproduces its synthetic source image exactly from the canonical game camera.
3. **Turned-view discrimination.** A known level top and a known upright front occupy the same canonical 1×1 footprint, but have different projected areas at yaw ±35 / pitch 35. The test also checks their world-space face normals and left/right symmetry.

The third test is intentionally a **test-harness capability check**, not an automatic quality score for arbitrary room geometry. A canonical projection match is still only a projection constraint.

## Shared mesh conformance

The same CI invocation also discovers
`tools/tests/test_vox_mesh_contract.py`, which mirrors
Twinrova's `tools/twinrova/test_mesh_contract.py`. Those ROM-free vectors
pin three low-level mesh behaviors: independent world/texture origins and
texel-center UVs, raised-row back/floor closure faces, and closure suppression
through `open_`. Keep the assertion bodies identical across the two
repositories. They test the shared mesh contract, not game-specific projection
or object relief.

## Real-scene acceptance remains separate

For actual geometry changes, follow `AGENTS.md`, `docs/vr/12-reassessment.md`, and `docs/vr/10-vox-remake.md`:

- rebuild the fixed rooms from the user's local dumps;
- render the original game view and both turned views with `python3 -m vox.scenes DUMPS OUT --what build`;
- inspect every output, especially the known high-risk cases (gate, blue house, west ledge, mushrooms, Link's house, garden, field bank);
- run the current world-space geometry checks and inspect tile/template reuse, collision levels, water/void, connected structures, and stairs/doorways;
- keep every generated image, mesh, atlas, and capture outside version control.

The game-view image check and the turned-view geometry review answer different questions. Never use the former to waive the latter.

## Scope and non-goals

- This does not assert that any ROM-derived scene is correct.
- It does not update or create pixel baselines.
- It does not test the game runtime, actor placement, collision behavior, renderer state isolation, Vulkan, or OpenXR.
- The existing PPU parity tests remain a separate byte-exact gate for the original 2D renderer.
