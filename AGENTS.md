# AGENTS.md — TMC VR / voxel reconstruction branch

This branch is a VR/3D research fork of Project Picori. It reconstructs a three-dimensional world from Minish Cap's own tile, sprite, collision, and room data. The capture/fitting pipeline and OBJ output are ahead of the in-game 3D/VR renderer; do not describe the branch as a playable VR port until that runtime exists and has been tested.

## 1. Read the branch's controlling documents
- Start with `docs/vr/README.md`, `docs/vr/01-blueprint.md`, `docs/vr/02-implementation-plan.md`, `docs/vr/09-sprints.md`, and the latest reassessment/errata documents.
- Read `docs/vr/12-reassessment.md` before changing tile/room reconstruction. It supersedes the earlier pixel-column-first assumptions where they conflict.
- Read `docs/vr/15-shared-geometry-core.md` before changing cross-project mesh contracts or the common relief behavior.
- Keep `tools/tests/test_vox_mesh_contract.py` synchronized with Twinrova's `tools/twinrova/test_mesh_contract.py`: the assertion bodies are a shared conformance contract. Picori owns the canonical `tools/vox/mesh.py`; review and pin any implementation change here before updating Twinrova's attributed copy and provenance test.
- Keep the shared object-presentation API in `tools/vox/object_model.py` synchronized with Twinrova's attributed `tools/twinrova/object_model.py`. Picori owns the canonical source; review/pin changes here first, then update Twinrova's copy, NOTICE, provenance test, and mirrored `test_object_model.py` conformance assertions. The API selects prebuilt base/relief asset references only; it does not discover objects or generate relief.
- Never use the integer labels from `tools/vox/objects.py` as durable object identities; they are per-run segmentation output. Adapters must supply stable source/template or authored instance keys before writing presentation manifests.
- Do not move Minish Cap tile/object/level semantics into the shared geometry layer. Per-object relief is a default-off presentation contract only; implement it against stable object identities and real accepted geometry, with a base-mesh/collision invariance test.
- Inspect the active branch, baseline commit, worktree, and the pinned Project Picori/upstream revision. Do not assume the `master` branch's current tree is this branch's source baseline.

## 2. ROM-derived asset policy
- No copyrighted ROM, extracted tile, palette, sprite frame, room dump, derived OBJ/mesh, texture, or harvested asset may be committed or uploaded as a CI artifact.
- Generate all ROM-derived content locally from a user-supplied, legally obtained ROM. Keep generated caches and dumps in documented ignored locations.
- Keep reproducible extraction/fitting code, coordinate/material manifests, and non-copyrightable metadata separate from actual derived artwork.
- Every local result must record the ROM identity/hash, region, source commit, tool version, command, and relevant pipeline parameters. A successful extraction is not permission to redistribute its output.

## 3. Reconstruction correctness
- Treat the game's tile/metatile tables, collision/action bytes, sprite-piece data, animation indices, palette/VRAM state, room state, and decompilation labels as separate evidence sources. Do not substitute inferred visual appearance for the game's actual collision or action semantics.
- Use tiles and reusable multi-tile templates as the primary reconstruction units where the reassessment specifies them. Keep tile identity keyed by its full tileset/layer/metatile identity; do not collapse distinct tiles that merely look alike.
- Preserve stable tile/template review identities. A correction should apply consistently to every room using that tile/template, not only to a per-run room or crop identifier.
- The game's camera-view image match is a constraint, not proof that reconstructed geometry is correct. Add checks that can fail: supported height bounds, no floating geometry, correct collision/ground level, water/void behavior, connected structures, doorway/stair continuity, and agreement across all placements of a shared tile/template.
- Label a measured dimension, source-backed rule, derived height, hand-authored override, heuristic classification, and unverified hypothesis distinctly. Preserve rejected methods and negative results in the reassessment log.

## 4. 3D/VR runtime constraints
- Follow the branch's documented ordering: PC 3D first, VR second; design camera/view state for one or two views without baking desktop-only assumptions into the scene model.
- Preserve the stated Vulkan 1.1 compatibility target and do not add ray tracing or a Vulkan 1.3-only dependency unless the plan is explicitly revised.
- Character voxelization from orthogonal sprites is a hypothesis-driven pipeline. Test pose correspondence, silhouette registration, disconnected components, occlusion/phantom volumes, transparent/blended sprites, and fallback extrusion; do not assume East/West mirroring or frame alignment without pixel-level verification.
- Keep room capture, offline fitting, OBJ inspection, and the future in-game renderer as separate stages. OBJ generation does not prove collision, animation, lighting, headset interaction, stereo comfort, or runtime performance.
- Do not claim the game has an integrated 3D/VR renderer while the branch README still identifies OBJ viewing as the available output.

## 5. Verification and performance
- Run deterministic tool/unit tests for room parsing, tile IDs, collision/action interpretation, sprite decode, geometry constraints, mesh topology, and stable review-key behavior.
- For changes to `tools/vox/mesh.py` or the canonical projection/reference rasterizer, run `python3 -m unittest discover -s tools/tests -p 'test_vox_*.py' -v`. This ROM-free fixture pins mesh coordinates, texel placement, canonical projection, and the ability of turned views to distinguish known top/front primitives; it does not replace real-room turned-view review.
- Rebuild the same reference rooms and object classes after changes. Preserve input hashes, commands, expected dimensions/face counts, and representative local-only renders.
- Test the native game and renderer separately from the GBA reference behavior. Use mGBA for the latter only; it cannot validate the new 3D or VR renderer.
- Benchmark with the same room/scene, camera, resolution, quality/LoD, runtime and build flags. Report warm-up, repetitions, median/spread, GPU/CPU and driver; do not compare to unrelated desktop glmark2 results.
- Extend existing CI and test workflows where possible. Do not add network-dependent or ROM-dependent jobs that cannot run reproducibly from permitted fixtures.

## 6. Upstream and living guidance
- Preserve the exact Project Picori baseline and review upstream game-code changes before porting them. A source change may alter room layouts, sprite tables, metatile identity, or collision semantics and invalidate derived reconstruction assumptions.
- Preserve attribution for adapted capture/fitting code and third-party libraries.
- Update the plan/progress/handoff and this AGENTS.md when verified reconstruction rules, asset policies, dependency pins, test tools, or renderer scope change. Remove obsolete pixel-based assumptions when the tile/template method supersedes them.

## 7. Comparative 3D reference: Four Swords From the Past

- Use [`docs/vr/13-four-swords-reference.md`](docs/vr/13-four-swords-reference.md) as a read-only comparative reference for projection cross-checks, immutable capture/render separation, camera-dependent visibility, sprite presentation fallbacks, renderer invariants, and regression-test design.
- Use [`docs/vr/14-projection-regressions.md`](docs/vr/14-projection-regressions.md) for the synthetic, ROM-free projection tests and the separate real-scene review requirements.
- The reference is [`inputloop/fourSwordsFromThePast`](https://github.com/inputloop/fourSwordsFromThePast). The comparison pins the reviewed reference revision and maps its coordinates explicitly: TMC `(x, depth, height)` corresponds to Four Swords `(x, y, z)`; both project picture row as `depth - height` / `y - z`.
- This is not an authority for Minish Cap behavior and is not a source of voxelization rules. `docs/vr/12-reassessment.md` and `tools/vox/` remain authoritative for TMC reconstruction. A canonical camera image match is necessary projection evidence, never proof of valid geometry.
- Prefer the transferable invariants: renderer consumes a synchronized read-only snapshot; enabling presentation does not alter gameplay state; canonical projection and turned-view geometry have separate tests; failures have explicit fallback behavior.
- Treat hinged walls, cutaways, faded scenery, and camera-facing sprite cards as presentation alternatives only. Do not let them replace coherent world geometry or the planned voxel character work.
- Do not import Four Swords' SNES-specific structures, code, assets, or software rasterizer by default. Before any proposed code adaptation, check exact-file provenance, the file and bundled-component licenses/notices, and compatibility with this repository's licensing obligations.
- The project's target remains PC 3D first, VR second, Vulkan 1.1 compatible, with no ray-tracing dependency. Any deviation requires an explicit revision to the controlling plan.
