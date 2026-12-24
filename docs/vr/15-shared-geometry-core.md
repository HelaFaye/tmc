# 15 — Shared geometry base

**Status:** initial cross-project contract, version 0.1  
**Canonical source during the bootstrap phase:** `HelaFaye/tmc:vr`  
**Reviewed revision:** `c9427e0ac4266cf7944666989dd3587943e4fbe2`  
**Canonical file:** `tools/vox/mesh.py`  
**Canonical blob:** `f7c8aa9283a95f8bbe58dde815984d2d36584aec`

## Purpose

Picori and Twinrova should share a small, game-neutral geometry base without
sharing either game's reconstruction semantics. This document defines the
boundary and the migration path. It does not declare Picori's complete
reconstruction pipeline to be a reusable library.

The first reusable unit is the low-level surface mesh builder. A future
standalone core may grow from this contract after a second consumer proves
which additional abstractions are genuinely common.

## What is shared

The current `mesh.build` primitive accepts a two-dimensional field of base
heights and rises and emits textured quad geometry:

- input arrays describe a surface in grid coordinates;
- world coordinates are ordered `(x, height, depth)`;
- world origin and picture/texture origin are independent;
- the result is vertices `V` with shape `(4Q, 3)`, quad indices `F` with
  shape `(Q, 4)`, and one texel-center UV pair per quad `UV` with shape
  `(Q, 2)`;
- `open_` marks cells for which closure faces must be omitted;
- the builder does not weld shared vertices, infer materials, classify
  collision, solve heights, segment objects, or choose a camera.

The present function still accepts a `ground` argument for compatibility,
but the current implementation does not read it. It is API debt, not a
semantic input contract. Do not build new behavior on that argument until
its intended meaning is resolved and tested.

The Picori camera relation `screen_row = depth - height` is a Picori
projection contract, not a promise about Oracle of Seasons. Each game adapter
must independently calibrate its original projection.

## What remains game-specific

Picori retains its Minish Cap room capture, tile identities, tile catalogue,
object grouping, templates, collision/action interpretation, height/level
solver, sprite handling, GBA state, and camera calibration.

Twinrova retains its Oracle room and state decoder, seasonal tileset and
graphics selection, GBC VRAM/palette reconstruction, tile substitutions,
collision interpretation, room/object identities, and GBC projection.

Picori's current tile/object/template workflow is the methodological
reference for reusable reconstruction units. Its Minish Cap classifiers,
thresholds, tile keys, collision values, and room heuristics are not shared
code and must not be copied into Twinrova as if they described Oracle data.

## Per-object relief: shared presentation contract

Relief is a derived presentation layer, not a change to source geometry or
gameplay collision. When implemented, both projects should expose the same
observable behavior:

1. A scene-level master toggle enables or disables relief presentation.
2. Each stable reconstructed object can independently opt in or out.
3. An object may select a relief profile/strength; the default is disabled.
4. The unmodified base mesh remains available and unchanged.
5. With relief disabled, the ordinary mesh and original-camera image path
   remain unchanged. Relief must not modify collision, walkability, room
   state, or source-derived measurements.

The stable object key is supplied by the game adapter. A transient crop,
viewer selection index, or renderer allocation must not become the durable
identity. The exact relief profile representation is intentionally deferred
until both consumers have real object geometry to exercise.

## Versioning and distribution

During bootstrap, Picori owns the canonical primitive and Twinrova carries a
small, attributed copy pinned to the exact Picori revision/blob. The copy
must not silently diverge. A provenance test in Twinrova locks its current
implementation body to the reviewed source.

Do not make Twinrova depend on Picori's full repository at runtime. Do not
add a third repository or package yet: one low-level primitive is not enough
evidence for a stable standalone library boundary. Extract a separate,
game-neutral core only when both consumers need multiple common primitives
or a versioned object/relief API.

Any future core revision must:
- preserve GPL-3.0-or-later terms and attribution;
- version the input/output contract and record exact source revisions;
- include synthetic fixtures that run in both projects without ROM assets;
- preserve each project's independent projection and game-specific tests;
- be adopted with reviewed diffs and pinned commits, not an unreviewed
  floating branch dependency.

## Migration order

1. Keep the current mesh primitive pinned and regression-tested.
2. Complete Picori's tile/object/template and geometry checks without moving
   TMC-specific logic into the shared layer.
3. Complete Twinrova's original 2D room reconstruction and GBC projection
   calibration before connecting decoded rooms to geometry.
4. Define a typed mesh/object interface only when actual consumer needs show
   which fields and operations belong in the common layer.
5. Add per-object relief as an opt-in derived surface and prove that disabling
   it leaves base geometry and collision unchanged.
6. Consider a standalone shared package only after the interface has two
   working consumers.

## Shared conformance suite

Both consumers carry matching ROM-free conformance tests for the same
surface-builder contract:

- a flat 2×2 field preserves independent world and texture origins, quad
  ordering, and texel-center UVs;
- a raised row emits the expected back and floor closure faces;
- the `open_` mask suppresses closure faces without changing the primary
  surface quads.

The mirrored tests live at
`tools/tests/test_vox_mesh_contract.py` in Picori and
`tools/twinrova/test_mesh_contract.py` in Twinrova. Update both when the
shared behavior changes. Picori runs
`python3 -m unittest discover -s tools/tests -p 'test_vox_*.py' -v`;
Twinrova's source-audit workflow discovers all `test_*.py` tests in
`tools/twinrova`.

The first Picori workflow run on intermediate commit
`a5ca5ebc5df73817e056f1f1430a7df94eb0d469` exposed a test-import-path
error (`ModuleNotFoundError: No module named 'vox'`). The test now adds
the repository's `tools/` directory to its import path; the corrected
six-test run and the final documentation-head run both passed.

The Picori documentation sweep at commit
`e61d5f565e3cc62146ad7abdc0ce8cbc7e7c5ce5` passed
[workflow run #26](https://github.com/HelaFaye/tmc/actions/runs/51642044947):
all 6 projection and shared-mesh tests passed. Twinrova's refreshed
documentation at commit
`ef3be33864e758332f7741055ed2def97eebb386` passed
[workflow run #58](https://github.com/HelaFaye/oracles-disasm/actions/runs/51642127554):
the Seasons source audit passed and all 26 structural, decoder, mesh,
provenance, and shared-conformance tests passed. These are ROM-free checks;
neither run claims original-image parity or 3D/relief correctness.

These vectors validate the shared mesh primitive only. They do not establish
game-specific projection, source decoding, collision semantics, relief
rendering, or runtime integration.

## Verification boundary

Synthetic mesh tests prove only the low-level coordinate, UV, face, and
closure behavior they exercise. Picori's turned-view projection test remains
specific to Picori's camera basis. Twinrova must add its own GBC projection
and real-room checks after 2D parity. Neither project's CI may contain ROMs,
captures, textures, or generated meshes.
