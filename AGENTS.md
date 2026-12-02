# Repository Guidelines

## Project Overview
Project Picori is a native PC port of **The Legend of Zelda: The Minish Cap**. It builds the zeldaret/tmc decompilation as a C/C++ SDL3 application, replacing GBA hardware with PC shims, VirtuaPPU rendering, and agbplay/VirtuaAPU audio. A SHA1-valid ROM is required for full asset extraction and runtime data.

## Architecture & Data Flow
- Entry flow: `port/port_main.c` initializes SDL3, assets, audio, input, and PPU, then enters `AgbMain()` in `src/main.c`.
- Game loop: input read -> task dispatcher (`TITLE`, `FILE_SELECT`, `GAME`, etc.) -> entity/script/UI/audio updates -> PPU render (`port/ppu`) -> SDL3 present.
- Core state is GBA-style global data: `gMain`, `gScreen`, `gUI`, `gSave`, `gRoomControls`, `gRoomVars`, `gEntityLists`.
- Entity system: fixed pool, max 72 entities, kinds include player, enemies, projectiles, objects, NPCs, player items, and managers. See `include/entity.h`, `src/entity.c`.
- Rendering: GBA VRAM/OAM/palettes -> `port/ppu/src/mode*.c` -> `port/port_ppu.cpp` -> SDL_Renderer or optional SDL_GPU (`port/port_gpu_renderer.cpp`).
- Assets: ROM -> `asset_extractor`/asset pipeline -> `assets/` or `dist/<version>/assets/`; runtime fallback can self-extract in slim builds.
- PPU changes: the software PPU is vendored in-tree at `port/ppu/` — edit it directly and guard with `tools/ppu_parity_check.sh` (byte-exact render parity gate). It is not a submodule; preserve upstream provenance and license notes in `port/ppu/README.md`.

## Key Directories
- `src/` — decompiled game logic: tasks, entities, enemies, objects, NPCs, UI, rooms, scripts, sound.
- `include/` — shared GBA engine structs, globals, entity/save/screen/map definitions.
- `port/` — PC port layer: SDL3 entry, renderer, audio, ROM loading, assets, config, ImGui/debug UI, save, crash reports.
- `port/ppu/` — vendored software GBA PPU renderer (GPL-3.0; was the `libs/ViruaPPU` submodule).
- `libs/VirtuaAPU/`, `libs/agbplay_core/` — audio emulation/playback components.
- `tools/` — build-time tools and asset utilities; `tools/CMakeLists.txt` builds many helper binaries.
- `scripts/` — developer/debug helpers such as `scripts/mazaal_gdb.gdb`.
- `docs/` — audits, parity notes, widescreen/audio/perf design documents.
- `mods/` — runtime asset override mods; see `mods/README.md`.
- `.github/workflows/` — CI/release matrix definitions.

## Development Commands
```bash
# Recommended full build; prompts when needed and stages dist/USA or dist/EU
python3 build.py --usa
python3 build.py --eur

# Slim build: binary + embedded extractor fallback, skips full asset staging
python3 build.py --usa --slim

# Direct incremental build
xmake f -y --game_version=USA
xmake build -y tmc_pc

# Useful feature builds
xmake f -y --game_version=USA --gpu_renderer=y
xmake f -y --pc_sanitize=y
xmake f -y --widescreen_width=384

# Asset/tool targets
xmake build -y asset_extractor
xmake extract_assets
xmake convert_assets
xmake build_assets

# Run staged binary
cd dist/USA && ./tmc_pc

# Headless/smoke run pattern
TMC_AUTOPLAY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./dist/USA/tmc_pc --no-audio
```

## Code Conventions & Common Patterns
- Core engine code is C; port/UI/renderer integration is C++17. Keep the C/C++ boundary explicit with `extern "C"` where needed.
- Preserve GBA behavior. PC-only fixes should be narrowly scoped and usually guarded with `#ifdef PC_PORT` or port-layer indirection.
- Prefer fixed-size pools, stack/static buffers, and existing globals over heap allocation in frame/render/update paths.
- Use existing GBA-style types and packed/layout-sensitive structs. Be careful with bitfields, pointer sizes, alignment, and save/ROM data layouts.
- Positions and velocities commonly use fixed-point/Q formats; avoid replacing them with floats unless the existing subsystem already does.
- Entity lifecycle and lists are centralized in `src/entity.c`; do not bypass pool/list helpers.
- Runtime settings go through `port/port_runtime_config.*` and persist to `config.json`.
- Logging is mostly `fprintf(stderr, "[tag] ...")`; keep frame-spam conditional or throttled.
- Rendering changes must respect pitch, visible width, widescreen toggles, SDL state churn, and zero-allocation frame loops.
- `port/ppu/` is vendored directly in-tree in this repository (not a submodule in the inspected layout). Edit it directly and run `tools/ppu_parity_check.sh`; do not refer to submodule patch entries unless the repository layout changes and the change is documented.

## Important Files
- `src/main.c` — `AgbMain()` and core task loop.
- `port/port_main.c` — native process entry and SDL/bootstrap flow.
- `port/port_ppu.cpp` — PPU presentation, scale/filter/aspect handling.
- `port/port_gpu_renderer.cpp` / `.h` — optional SDL_GPU presentation path.
- `port/ppu/src/mode1.c` — primary software PPU implementation; the former mode-2 affine path is consolidated into this file (see `port/ppu/README.md`).
- `port/port_runtime_config.cpp` / `.h` — config defaults, input bindings, renderer/upscale/runtime options.
- `port/port_rom.c` — ROM loading, SHA1/region handling, ROM-derived data setup.
- `port/port_asset_loader.cpp` — runtime asset lookup and fallback behavior.
- `port/port_audio.c`, `src/sound.c` — PC audio backend and original sound engine integration.
- `port/port_imgui_menu.cpp`, `port/port_debug_menu.cpp` — F8 menus and debug tooling.
- `xmake.lua` — primary build graph, options, packages, submodule/dependency declarations, and target configuration. The PPU is vendored directly under `port/ppu/`, not maintained as a submodule patch.
- `build.py` — user-facing build orchestrator.
- `README.md`, `INSTALL.md`, `CHANGELOG.md` — user setup, build notes, release context.

## Runtime/Tooling Preferences
- Primary build system: **xmake 2.7.0+**. Use `build.py` for full user-style builds and direct `xmake build -y tmc_pc` for focused incremental checks.
- Required native deps vary by platform; common deps include `git`, SDL3, libpng, fmt, and nlohmann-json. xmake vendors several packages.
- Python 3 drives `build.py` and helper generators such as `tools/generate_sounds_embed.py`.
- CMake is used for tools (`tools/CMakeLists.txt`), not as the main project build entry.
- Supported staged runtime expects `dist/USA/` or `dist/EU/` with `tmc_pc`, `baserom.gba`, `assets/`, and `sounds.json` unless using slim/self-extract mode.
- Config and saves are runtime-local: `config.json`, `tmc.sav`, optional save profiles.

## Testing & QA
- There is currently **no formal unit-test target**; `xmake test` is not valid for this project.
- Minimum verification for code changes: `xmake build -y tmc_pc` plus a smoke run that reaches `Port layer initialized. Entering AgbMain...`.
- Full packaging verification: `python3 build.py --usa` or `python3 build.py --eur` when ROM/assets/package behavior is affected.
- Useful smoke env: `TMC_AUTOPLAY=1`, `SDL_VIDEODRIVER=dummy`, `SDL_AUDIODRIVER=dummy`, and `--no-audio` for headless launch checks.
- Renderer/PPU changes should test the relevant backend and scale path: software SDL_Renderer, SDL_GPU when enabled, nearest/internal-scale/xBRZ as applicable.
- Manual QA tools: F8 debug menu, F9 bug report capture, F5/F6 quicksave/load, F7 TTS toggle, F12 upscaler cycle.
- CI is triggered by `.github/workflows/ci.yaml` and delegates its native platform matrix to the reusable `.github/workflows/_build.yaml`; release-specific packaging is defined separately. Check the workflows before changing CI so new checks extend existing matrix/jobs instead of duplicating them. Linux release/build coverage includes SDL3 audio backends (`alsa`, `pulseaudio`, `pipewire`).
- `tools/ppu_bench.c` is a manual VirtuaPPU benchmark/parity helper, not a CI test.
## Additional session, planning, and verification discipline

- Before each task, check the actual branch and worktree; this repository has active work on non-default branches. Do not assume master is the development branch or switch branches without preserving the current work.
- Read the active `.planning/m4/PLAN.md` and `.planning/m4/FINDINGS.md`, plus the relevant README and dated audit/design documents under `docs/`. Check the current branch and tree before assuming a dedicated handoff exists; create or update one only when the task is substantial or must be handed to another engineer. For substantial work, update the relevant plan and progress record during the work, then update the relevant project record and any existing handoff at the end of the session; create a concise handoff only when the work warrants transfer with exact commits, files, commands, CI runs, results, and next steps.
- Keep native PC-port correctness and original GBA reference behavior as distinct targets. Use native builds and smoke/integration runs for the PC port; use mGBA or another validated GBA emulator for reference-game behavior. Never treat one target's test as proof for the other.
- Preserve ROM provenance and region identity. Verify supplied ROM hashes against the supported values, keep copyrighted ROMs out of the repository and CI artifacts, and use synthetic ROM fixtures where full game data is unnecessary.
- For rendering, audio, input, memory layout, or timing changes, add a regression test or capture when practical and compare against a known-good baseline. Keep performance claims tied to the same scene, build options, device, and repeatable measurements.
- Make CI do the repeatable work: maintain the existing cross-platform build matrix and add targeted tests for regressions rather than relying on manual smoke tests alone. Verify the actual Actions run before calling CI green.

## Regular upstream and dependency review

This fork builds on the Zelda Minish Cap decompilation and consumes third-party rendering/audio components and platform libraries.
- At the start of work touching an integration, check the authoritative upstream repository, supported development branch, recent commits, tags/releases, changelog, and relevant security advisories.
- While the integration remains active, repeat this review at least monthly and before releases or major integration milestones. Record the review date, exact upstream refs/versions, relevant changes, and whether each was adopted, deferred, or rejected with a reason.
- Check for upstream fixes to known local issues, API/ABI changes, compatibility breaks, and security fixes. Do not assume a locally pinned version is current merely because it builds.
- Compare changes before adopting them. Prefer narrow, reproducible updates or backports over blind merges. Preserve local modifications, patch provenance, hashes, attribution, and license notices.
- Run the upstream component's applicable tests and this repository's integration tests after updates. Keep version pins when a newer revision is not yet validated, and explain why.
- Contribute generally useful fixes to the project that owns the defect when appropriate; link the upstream issue, PR, or commit in the local progress/handoff record.

## Shared engineering rules

- Read the current implementation and trace call/data flow before changing code. Inspect branch, worktree, diffs, remotes, and dependencies first; preserve existing work and do not assume the default branch is active.
- Keep changes small, evidence-led, and regression-tested. Separate implementation, plans, hypotheses, and verified results. Record exact commands, commits, CI links, limitations, and next steps in the existing plan/progress/handoff records.
- Verify the actual target: native PC behavior, GBA behavior in mGBA, and fx-CG50 behavior in a validated calculator emulator or on-device are distinct evidence categories. A host build does not prove SH-4A ABI, GBA gameplay correctness, hardware timing, or performance.
- Extend existing GitHub Actions workflows and their matrices where possible. Add a separate workflow only for a genuinely distinct trigger, permission, schedule, or runtime requirement; do not duplicate the same build/test setup.
- Verified GitHub fork metadata: parent repository is `999sian/tmc`; canonical source repository is `zeldaret/tmc`. Review the source at least monthly while this port is active, before releases/major integration work, and whenever touching inherited game code. Check exact submodule/dependency pins and upstream changes for zeldaret/tmc, SDL3, agbplay, and audio/rendering components; preserve local patches/licensing and test both component and PC-port integration.
- Keep this AGENTS.md current as verified project constraints, paths, commands, target coverage, dependency relationships, or recurring failures change. Update the narrowest applicable instruction file in the same workstream; remove stale or contradicted guidance and keep detailed procedures in the authoritative docs.

## Common workflow requirements

- Before code changes, inspect the actual implementation, active branch/worktree, remotes, relevant submodules, and existing plan/progress records. The architecture and commands above are current guidance only; verify them if the tree changes.
- Keep CI checks integrated into the existing `ci.yaml` / `_build.yaml` and release workflow structure. Extend the reusable build matrix or existing jobs when possible; add a separate workflow only for a distinct trigger, permissions boundary, schedule, or runtime requirement.
- Review zeldaret/tmc upstream and relevant component sources regularly. In particular, compare the exact checked-out submodule revisions and dependency pins for `libs/VirtuaAPU`, `libs/tmc-Android-Experimental`, `libs/tmc-Modern-Launcher`, SDL3, agbplay, and other material dependencies. The in-tree PPU is a separately vendored snapshot with its own provenance; do not treat it as a live submodule.
- Preserve supported ROM hashes and region distinctions. The README currently lists USA, EU, and JP, while `build.py` documents JP as ROM/header-gated; verify the exact build path and generated JP offset header before claiming JP builds are supported in a given checkout.
- Keep plan, progress, handoff, and evidence records aligned with actual CI and runtime results. Update this AGENTS.md when verified changes affect build commands, target support, PPU layout, dependency provenance, test coverage, or recurring failure modes.


## 13. Living guidance and CI integration

- Keep this AGENTS.md synchronized with verified project reality. When a task confirms a durable architecture constraint, corrects a path/command, changes a dependency or submodule relationship, reveals a target/emulator limitation, or adds a repeatable test, update this file in the same workstream.
- Remove superseded statements rather than appending contradictory notes. The source of truth for the PPU's vendored origin and current source layout is `port/ppu/README.md`; keep build/test command references aligned with `build.py`, `xmake.lua`, and the actual CI workflows.
- Integrate new deterministic checks into `.github/workflows/ci.yaml`, its reusable `_build.yaml` matrix, or the existing release workflow according to purpose. Do not add a separate workflow that repeats the same push/PR triggers or build setup. A separate workflow is appropriate only for a distinct schedule, permissions boundary, trigger, or runtime.
- Keep the build/test guidance explicit about what is not currently available: do not invent an `xmake test` target. Add a formal target only when a real test harness exists and is wired into CI.
