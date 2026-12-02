# AGENTS.md — fx-CG50 port branch

This branch ports Project Picori to the Casio fx-CG50. It is a separate target from the SDL3 desktop build: do not treat a successful PC build as calculator evidence, and do not pull PC-only subsystems into the calculator target without an explicit design decision.

## 1. Read the active engineering record first
- Read `docs/fx-cg50-port-plan.md`, `docs/fx-cg50-progress.md`, the latest D1 paging/probe notes, and any current `docs/handoff-fxcg50-*.md` before changing the calculator port.
- Verify the checked-out branch and commit. The calculator work lives on `fx-cg50` and related WIP branches; do not assume `master` is the active worktree.
- Keep the plan, progress log, probe notes, and engineer handoff synchronized with actual code and CI evidence. Update the relevant records at the end of each substantial work session.
- Preserve user work and ROM provenance. Never commit ROM images, ROM-derived assets, proprietary data, credentials, or local calculator dumps.

## 2. Calculator target is not the PC target
- Target: Casio fx-CG50 / SH7305 (SH-4A), 32-bit big-endian, no FPU, running under fxSDK/Gint. Record the exact fxSDK/Gint revisions, calculator OS, emulator revision, and build flags for every relevant result.
- Keep the calculator platform implementation in `port/fxcg/`. The PC SDL3, ImGui, SDL_GPU, desktop audio, and other PC-only components must not leak into the calculator link or runtime.
- Preserve GBA game semantics while keeping the calculator ABI, memory layout, endian conversion, alignment, fixed-point arithmetic, stack use, and RAM budget explicit.
- Do not transfer PC pointers, host packing, little-endian assumptions, or 64-bit layouts into SH-4A code without checking the actual target representation.
- Distinguish a host-side calculator configuration build from a real SH-4A cross-build, emulator run, and physical fx-CG50 result.

## 3. D1 paging and startup safety
- The D1 ROM window and its TLB refill/eviction path are privileged, architecture-sensitive code. Read the current paging design and the relevant SH-4A hardware manual and Gint implementation before changing exception, P1/P2, UTLB, ITLB, or `LDTLB` behavior.
- Preserve the fail-closed startup gate: do not enable normal ROM-backed game execution until the current D1 hardware requirements have been proven on the actual target. A passing software probe or patched emulator is not hardware proof.
- Treat the P2 trampoline, register preservation, exception state, branch delay slots, cache invalidation, TLB ordering, and all post-TLB memory accesses as explicit invariants. Add a focused regression for each corrected failure mode.
- Keep read-only OS-state probes separate from experiments that modify TLB state. Do not run a probe against a real calculator merely because its add-in compiles; follow the plan's exact safe sequence and retain its output.
- Test missing, corrupt, short, and boundary page reads. Validate the page-pak identity, index, offsets, lengths, checksums, and decompression result before exposing page contents to game code.

## 4. Page-pak and fxLauncher contract
- The `external/fxLauncher` submodule provides the calculator link/page-pak reader and decompression components. Inspect its exact checked-out commit and local changes before using or updating it.
- Keep PCPK format, page size, raw/DEFLATE representation, index, cache policy, framing, protocol version, and resume semantics consistent between Picori and fxLauncher. Update both sides' design records when a shared contract changes.
- Do not bypass the bounded cache or turn page reads into unbounded allocations. Preserve the measured RAM envelope and distinguish add-in RAM, system DRAM, PSRAM, and calculator storage.
- Treat every preload, cache fill, eviction, failed read, and decompression result as a measurable event when it affects performance or recovery.

## 5. Verification and emulator boundaries
- Use the existing fx-CG50 workflows and tests as the authoritative starting point: `.github/workflows/fxcg50-emulator.yml`, `.github/workflows/fxcg50-bigendian.yml`, the applicable jobs in `.github/workflows/ci.yaml` and `.github/workflows/_build.yaml`, and the exact scripts named by the active plan.
- Extend those workflows/jobs when the trigger and purpose fit. Keep distinct calculator-emulator, endian-parity, and hardware-artifact jobs separate only where their target/runtime or evidence boundary genuinely differs. Do not create duplicate build/setup lanes.
- The pinned Casio emulator can validate only the behavior its model implements. A test-only MMU/TLB extension is not a complete SH7305 or OS emulation. Record which hardware registers, caches, exceptions, system calls, and timings are absent or approximated.
- Use mGBA only as a reference for GBA game behavior, not as a calculator emulator. `qemu_esp32` is for ESP32 firmware, not SH-4A calculator execution.
- Preserve byte-exact PPU parity checks with `tools/ppu_parity_check.sh` when the shared renderer changes. The PPU is vendored in-tree at `port/ppu/`; it is not a submodule patch stack.
- Do not invent an `xmake test` target. Use the test harnesses and commands that actually exist in this branch and the active CI workflows.

## 6. Hardware and data safety
- Record calculator model, OS version, add-in hash, toolchain, ROM SHA-1/region, page-pak hash, probe build flags, and exact test procedure for physical evidence.
- Never claim calculator gameplay, OS compatibility, TLB safety, storage throughput, serial voltage, or timing from a host build or emulator-only result.
- Use read-only probes by default. TLB-changing, memory-mapping, reset, or OS-interaction experiments require a documented safe state, recovery plan, and explicit authorization.
- Keep the external ESP32-S3 interface electrically unconnected until voltage levels, pin identity, and the required interface behavior have been independently verified.

## 7. Upstream and dependency review
- Review `zeldaret/tmc` for inherited game code and the exact fxSDK/Gint and fxLauncher revisions for calculator behavior. Compare exact pins; do not blindly merge the desktop project's current branch into the calculator branch.
- Preserve source provenance and license notices for vendored code. Upstream generic fixes when appropriate, but keep target-specific platform code and patches separable.
- Update this guide when verified calculator architecture, build commands, probe limits, dependency pins, or hardware safety constraints change. Remove superseded rules instead of appending contradictory notes.
