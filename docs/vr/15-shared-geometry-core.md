# 15 — Shared geometry base

**Status:** shared geometry and object-presentation contract, version 0.2  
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

Relief is a derived presentation layer, not a change to source geometry
or gameplay collision. The shared selector and manifest behavior are now
implemented in `object_model.py`:

1. A scene-level master toggle and per-object opt-in must both be enabled.
2. Both switches default off; an object can carry an optional named profile.
3. The unmodified base mesh reference remains available and unchanged.
4. If relief is requested but no derived relief reference exists, selection
   fails closed to the base reference and reports the relief as unavailable.
5. Relief selection never changes collision, walkability, room state,
   measurements, or the original-camera reconstruction.

The stable object key is supplied by the game adapter. A transient crop,
viewer selection index, room-local segmentation label, or renderer allocation
must not become the durable identity. The named profile's geometry semantics,
the relief asset generator, and viewer/UI controls remain deferred until both
consumers have accepted object geometry to exercise them.

## Versioning and distribution

Picori owns the canonical mesh and object-presentation modules;
Twinrova carries attributed copies pinned to exact Picori revisions/blobs.
Twinrova's provenance tests lock both implementation bodies to their reviewed
sources. Do not make Twinrova depend on Picori's full repository at runtime.

There are now two reusable operations and mirrored synthetic contracts, but
neither adapter has yet exercised the object-presentation API with accepted
game-derived object geometry. A standalone package may be considered only
after both adapters use the two contracts with real stable object instances
and a package boundary can be validated without importing either game adapter.

Any future core revision must:
- preserve GPL-3.0-or-later terms and attribution;
- version the input/output contract and record exact source revisions;
- include synthetic fixtures that run in both projects without ROM assets;
- preserve each project's independent projection and game-specific tests;
- be adopted with reviewed diffs and pinned commits, not an unreviewed
  floating branch dependency.

## Shared object identity and relief presentation API (schema v1)

The second reusable operation is a game-neutral object-presentation model in
`tools/vox/object_model.py`. Twinrova carries its attributed copy at
`tools/twinrova/object_model.py`. The reviewed Picori source is commit
`72d19e038dfb55255522d9cfed26f7520546ded3`, blob
`5c8b72b040a179ea9b35a506072a706f34c0e4af`. Twinrova's
`test_mesh_provenance.py` pins the implementation body and NOTICE records
the source revision and GPL-3.0-or-later attribution.

The API intentionally contains presentation metadata only:

- `StableObjectIdentity(adapter, key)`: a durable, adapter-namespaced object
  instance identity. The adapter owns the key. It must not be a per-run
  connected-component label, renderer allocation, transient selection index,
  or room-crop index.
- `ObjectPresentation`: the stable identity, a required `base_mesh_ref`,
  optional `relief_mesh_ref`, object-level `relief_enabled` (default
  `false`), and optional named `relief_profile`.
- `ScenePresentation`: the scene-wide `relief_enabled` master switch,
  default `false`.
- `resolve_mesh(object, scene)`: selects the derived relief reference only
  when both the scene master and object opt-in are enabled. Otherwise it
  selects the unchanged base reference. If relief is requested but no
  `relief_mesh_ref` exists, it fails closed to the base reference and reports
  `relief_available=false`; callers must expose that unavailable state.
- `create_manifest` / `parse_manifest`: deterministic, versioned JSON
  interchange (schema version 1) with unique object identities per scene.

Example schema-v1 manifest (references are illustrative, not generated assets):

```json
{
  "schema_version": 1,
  "scene": { "relief_enabled": false },
  "objects": [
    {
      "identity": {
        "adapter": "picori.tmc",
        "key": "template:tree-oak:instance:field-west-01"
      },
      "base_mesh_ref": "base/field-west/tree-01.obj",
      "relief_mesh_ref": null,
      "relief_enabled": false,
      "relief_profile": null
    }
  ]
}
```

The model does **not** discover objects, generate relief geometry, own a
renderer/UI, or carry collision, traversal, source-state, or measured-geometry
fields. Each adapter must establish accepted geometry and stable instance
identities before publishing these records. The selectors only choose between
already-produced asset references; they do not mutate either mesh.

The room-local integer labels returned by Picori's current
`tools/vox/objects.py` are segmentation results, not durable object IDs.
Do not persist them as `StableObjectIdentity.key`. Picori must derive any
durable key from its stable source/template or authored object catalogue.
Twinrova must derive its keys from a verified Oracle object/placement model,
after image parity and semantic reconstruction.

The tests `tools/tests/test_vox_object_model.py` and
Twinrova's `tools/twinrova/test_object_model.py` mirror the same assertions.
Keep their test bodies and the canonical/vendor implementation aligned.
This is the first reusable object-level operation; it is not evidence that
either project has completed object-level relief rendering.

## Migration order

1. Keep the current mesh primitive pinned and regression-tested.
2. Complete Picori's tile/object/template and geometry checks without moving
   TMC-specific logic into the shared layer.
3. Complete Twinrova's original 2D room reconstruction and GBC projection
   calibration before connecting decoded rooms to geometry.
4. Adopt the versioned object-presentation API only after each adapter
   supplies stable object-instance identities and accepted base mesh refs.
5. Generate relief as a separate derived asset only for accepted objects;
   keep the base mesh and collision/state untouched, and prove the selector
   returns the base asset when either toggle is off.
6. Consider a standalone shared package only after both consumers exercise
   the mesh and object-presentation contracts with real adapter data.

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

The mirrored object-presentation tests are
`tools/tests/test_vox_object_model.py` and
`tools/twinrova/test_object_model.py`. They cover schema-v1 round-trip and
determinism, unique stable IDs, default-off behavior, scene/object toggle
composition, and missing-relief fallback. Twinrova's provenance regression
also pins the object-model implementation body to the exact Picori source
commit/blob.

The first Picori workflow run on intermediate commit
`a5ca5ebc5df73817e056f1f1430a7df94eb0d469` exposed a test-import-path
error (`ModuleNotFoundError: No module named 'vox'`). The test now adds
the repository's `tools/` directory to its import path; all corrected
subsequent runs passed.

The current Picori branch head
`80162c17a304b4c4ff6349fd216519468dc6310f` passed
[workflow run #38](https://github.com/HelaFaye/tmc/actions/runs/51644685120):
all 15 ROM-free projection, mesh, and object-presentation tests passed.
Twinrova branch head
`d1012f3c5dbf55392f03f3d01bb1d28bc549b8f2` passed
[workflow run #80](https://github.com/HelaFaye/oracles-disasm/actions/runs/51644897341):
the Seasons source audit and all 37 tests passed, including mesh provenance
and the mirrored schema-v1 object-presentation suite. These checks use
synthetic presentation references and checked-in source data; they do not
claim Oracle original-image parity or relief geometry correctness.

The object-presentation conformance tests also run in both consumers.
They validate schema-v1 identity, deterministic manifests, both-toggle
selection, object opt-out, default-off behavior, and fail-closed selection
when a requested relief asset is absent. They use synthetic references only;
they do not establish stable game-object extraction or relief geometry.

These vectors validate the shared mesh primitive only. They do not establish
game-specific projection, source decoding, collision semantics, relief
rendering, or runtime integration.

## Verification boundary

Synthetic mesh tests prove only the low-level coordinate, UV, face, and
closure behavior they exercise. Picori's turned-view projection test remains
specific to Picori's camera basis. Twinrova must add its own GBC projection
and real-room checks after 2D parity. Neither project's CI may contain ROMs,
captures, textures, or generated meshes.
