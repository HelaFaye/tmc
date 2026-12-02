# Handoff: fx-CG50 demand paging, telemetry, and resumable Japanese TAS collection

**Date:** 2026-12-02  
**Repository:** `HelaFaye/tmc`  
**Working branch:** `wip/fxcg-pak-read-stress-isolation`  
**Branch head at handoff:** `8c68f4b4147918e2dbf01c213aabd3713c8cf004`  
**Draft PR:** [#1 — fx-CG50: demand-page ROM data with a CLOCK cache](https://github.com/HelaFaye/tmc/pull/1)

This handoff records the current implementation, hardware evidence, outstanding risks, and the next engineering phases. It deliberately distinguishes what is implemented from what is only designed.

## 1. Current result and immediate next action

The physical calculator previously passed:

- The synthetic D1 pager probe: all eight stages passed.
- The memory-only inflate stress: 3,000/3,000.
- The aligned unbuffered PCPK read stress: 3,000/3,000.

It then reset while the old startup code eagerly inflated and pinned the common baseline. The final flushed progress marker was page 193 of 280. This isolates the remaining failure to the old eager warm-up path; it does not identify a particular page or prove that all possible file operations are fault-free.

The current branch removes that eager warm-up. **The new lazy gameplay artifact has not yet been tested on the physical calculator.** The next physical test is to install the current `Picori-D1-LAZY.g3a` from the Actions artifact `fxcg50-d1-pager-hardware`, keep the same `/Picori.pak`, run it from startup into actual gameplay, and retrieve `/PICORI.LOG`. Confirm that the log reaches:

```
rom: baseline deferred count=280; pages inflate on demand
Port_LoadRom done
```

Then exercise several room/area transitions, repeated visits, doors/warps, and a longer uninterrupted play interval. Record resets, stalls, missing-page failures, and actual frame continuity. The old stress loop is now opt-in and should not be enabled for the normal lazy gameplay artifact.

## 2. Repository and CI state

### Branch and PR

- Branch: `wip/fxcg-pak-read-stress-isolation`
- Head: `8c68f4b4147918e2dbf01c213aabd3713c8cf004`
- Draft PR: [#1](https://github.com/HelaFaye/tmc/pull/1), base `fx-cg50`.

### Latest known verification

The latest run for this branch was the **fx-CG50 emulator smoke test**, run ID `46857508237`:

[Open successful emulator workflow](https://github.com/HelaFaye/tmc/actions/runs/46857508237)

Its single job completed successfully, including:

- fxSDK / SH-4A toolchain setup and calculator-target compile.
- D1 synthetic pager probe in the emulator.
- PCPK-backed D1 pager probe, including the aligned descriptor file path.
- Missing-pak fail-closed test.
- **Host ROM page-cache replacement regression.**
- Hardware D1 pager build.
- Hardware add-in artifact upload.

The workflow artifact is named `fxcg50-d1-pager-hardware` and includes the current hardware build. The workflow copies the normal D1 artifact as `Picori-D1-LAZY.g3a`; inspect the ZIP manifest before distributing it.

The normal multi-platform CI run for the same head (`46857508396`) was **cancelled**, not passed. Earlier branch revisions had multiple platform build passes, but they do not substitute for a completed run at this exact head.

The big-endian workflow (`46857498898`) failed with zero jobs. It has not produced a meaningful big-endian test result. Investigate the workflow trigger/job creation separately; do not interpret it as a code test failure or a pass.

## 3. What is implemented at this head

### PCPK reader

Relevant file: `port/fxcg/fxcg_rom.c`

- Pak reads use descriptor-based `open/lseek/read`, not stdio buffering.
- Each request is issued from a 4-byte-aligned file offset with a length rounded to a 4-byte multiple, landing in add-in RAM scratch storage.
- Interrupted `lseek`/`read` calls retry at the same aligned offset.
- PCPK header, metadata and individual packed-page payload bounds are checked against the actual file size.
- The reader rejects incomplete page payloads instead of continuing from an uncertain file position.

The calculator's 3,000-read hardware stress completed, so this is considerably better supported than the original stdio path. Continue to keep the actual calculator test as the authority for the OS filesystem implementation.

### Demand paging and CLOCK cache

Relevant files:

- `port/fxcg/fxcg_rom.c`
- `port/fxcg/fxcg_rom.h`
- `port/fxcg/fxcg_tlbh.S`
- `port/fxcg/CMakeLists.txt`

The runtime no longer walks the PCPK baseline and inflates it at startup. Baseline page IDs remain metadata; only a page actually touched by the game is fetched and inflated.

There are 352 cache frames. The SH-4A operand-cache alias constraint requires parity separation:

- 176 frames for even ROM pages.
- 176 frames for odd ROM pages.

The current per-parity replacement is CLOCK/second chance. A hit sets a frame's reference bit; a scan clears referenced bits for a second chance and selects a cold, unpinned frame. The existing P2 UTLB invalidation-before-frame-reuse sequence remains in place.

The TLB miss handler maps resident pages directly. For a nonresident page it enters the normal-context upcall, which reads and inflates the requested page, then retries the original faulting instruction. The synchronous fault path is correctness-first and can still stall on a cold page.

The old 3,000-inflate / 3,000-read diagnostic is now behind `TMC_FXCG_PAK_STRESS`; it is not implied merely by enabling BOOTLOG. Normal BOOTLOG builds can therefore log startup milestones without adding the stress delay.

### Host replacement regression

File: `port/fxcg/tests/test_rom_cache.c`

The workflow builds a synthetic 16 MiB ROM and PCPK, runs the host page-cache test, and checks that a recently reused page survives same-parity cache pressure. The host replacement test passed in run `46857508237`.

Do not treat that host test as proof of the SH-4 TLB invalidation behavior; that remains covered by the hardware/emulator pager probes and ultimately the physical calculator.

## 4. Why read-ahead is still needed

Lazy demand paging avoids unnecessary work at startup, but it does not by itself guarantee uninterrupted playback. A first touch to a cold page still incurs storage I/O and DEFLATE work in the fault upcall before the game can continue.

The next performance step should be a **bounded read-ahead buffer for the current and nearby/likely-next areas**:

1. Retain the current area's hot pages.
2. Use the current area's room identity and PCPK room manifests to identify likely next-area pages.
3. Prefetch only a bounded number of pages while there is safe time before the transition or during a loading/fade interval.
4. Keep a reserve of free frames in each parity for demand faults.
5. Never let prefetch evict the current area's active working set merely to fill the speculative buffer.
6. Cancel or reprioritize stale prefetch work when the player takes a different exit.
7. Track prefetch usefulness: pages prefetched and subsequently used, pages prefetched but evicted unused, demand faults avoided, and time/frames spent reading and inflating.

The pack contains room/manifest metadata, but the D1 runtime currently does not expose a complete room-transition prefetch API. Do not claim that read-ahead is implemented. First trace a reliable room/area transition point in the game state machine, then build a small API that queues page IDs from the current/adjacent manifest. Keep storage I/O out of the TLB-miss assembly handler. Avoid speculative work in interrupt-masked or otherwise unsafe contexts.

The historical working-set observation was 280 common pages plus up to roughly 33 additional pages for one measured room. That aggregate total is not enough to prove the cache can hold the set: because of parity splitting, compute the even/odd counts separately and retain a demand-fault reserve in both pools. Recalculate this from the latest accepted manifests, not from the old aggregate alone.

## 5. Statistics: keep counters, not a trace

The user explicitly wants compact ongoing counts for how often specific pages and addresses are accessed, not an event log. The data will later support storage ordering, grouping, prefetch decisions and eviction tuning.

There is currently only the existing aggregate `FxcgRomStats` (`fetches`, `evictions`, `invalidations`, `upcalls`). **Per-page and per-address counters have not been implemented.** The existing Linux `port_rom_touch.c` mechanism is also not this feature: it records only the first touch of each 4 KiB page in the load/play phases using `mprotect` and SIGSEGV.

### Important measurement distinction

On the calculator, the D1 TLB handler sees a page fault when a page is not mapped/resident. Once the page is mapped, ordinary reads from that page do not fault. Therefore counters incremented in `Fxcg_RomServiceFault()` are **page-fault / residency-miss counts**, not total CPU reads.

For actual per-access frequency, use the instrumented mGBA run described below. Keep the calculator counters too, because they report real cache misses, reloads and eviction behavior on hardware.

### Compact calculator diagnostics proposal

- Add a saturating `uint32_t page_faults[4096]` table (16 KiB) indexed by ROM page.
- Add a small fixed-capacity exact-address table (for example 512 or 1,024 address/count pairs) with a deterministic bounded collision policy and an overflow counter. Do not silently merge unrelated addresses.
- Keep total fault, fetch, eviction, invalidation, upcall and prefetch counters.
- Use saturating counters rather than wraparound.
- Persist only on explicit diagnostic flush or normal shutdown; do not perform filesystem writes in the TLB handler or on every access.
- Version the binary format and include ROM/pak fingerprint, firmware/build ID and counter semantics.
- Make telemetry opt-in so normal playback is not distorted by logging.

The TLB miss handler already reads the faulting virtual address (TEA) into `r0` and derives the page in `r3`. If the exact fault address is to be retained, append a field at the end of `struct FxcgRomSave` (offset 56) so all current assembly offsets 0–52 remain unchanged, and store raw TEA in `fxcg_tlbh.S` before the registers are restored/clobbered. Update the C struct, assembly comments, layout assertions/tests, and handler tests together. Validate this carefully; this code runs in a sensitive TLB-miss path.

For storage-layout decisions, a page-frequency table plus bounded exact addresses is enough to start. Avoid timestamps and per-access records. Counts alone do not retain ordering; use the TAS frame cursor/checkpoint windows and room manifests when making temporal prefetch plans.

## 6. Japanese-ROM 100% TAS collection in mGBA

The user wants an automated CI run against the Japanese ROM and a 100% TAS, collecting the aggregate page/address counts. Runs must be resumable after interruption.

### Existing assets workflow

`.github/workflows/_build.yaml` already:

- Checks for `ASSETS_TOKEN` and repository variable `ASSETS_REPO`.
- Checks out the private assets repository when those are configured.
- Copies `baserom.gba`, `baserom_eu.gba`, and optional `baserom_jp.gba`.
- Runs a multi-region boot gate for the Japanese ROM when it exists.

That is only a boot-to-`Entering AgbMain` gate. It does **not** run a 100% TAS or collect per-read access counts. Do not assume the TAS file is already available in CI. Confirm its exact source, filename, format, and hash with the user or private assets owner. Never put a ROM or copyrighted ROM-derived payload into this repository or a public artifact.

### Existing PC ROM-touch tooling

- `port/port_rom_touch.c` / `.h`: Linux-only first-touch page tracking. It records the first frame each 4 KiB page is touched in load and play phases; it does not count every access or addresses.
- `scripts/fxcg/rom_touch_sweep.sh`: room-by-room scripted warp/capture, using the native PC port, `TMC_AUTOPLAY`, `TMC_ROOMCAP`, `TMC_ROM_ONLY=1`, and `TMC_ROM_TOUCH_LOG`.
- `scripts/fxcg/rom_touch_boot.sh`: power-on/title/file-select/new-file capture.
- `scripts/fxcg/rom_touch_report.py`: summarizes those existing first-touch logs.
- `scripts/fxcg/build_page_pak.py`: validates ROM fingerprint, builds PCPK v1, and emits page/room/baseline metadata.

These are useful prior tools, but they are not the requested mGBA + Japanese 100% TAS measurement pipeline. Existing `tests/fxcg50-bigendian/input-intro.txt` is an intro input script, not evidence of the requested 100% TAS.

### mGBA instrumentation approach

An initial source inspection of upstream mGBA `src/gba/memory.c` found the ROM read paths in the GBA load handlers (`GBALoad8`, `GBALoad16`, `GBALoad32`, including ROM region cases). No mGBA instrumentation has been added to this repository yet.

Next engineer should:

1. Pin a specific mGBA release/commit in CI; do not build an unpinned moving branch.
2. Build an instrumented headless mGBA runner or a small harness around libmgba. Use the Japanese ROM and the verified TAS input stream.
3. Audit the interpreter and any dynarec/fast-memory path. Prove every relevant ROM read reaches the counters, or force a deterministic interpreter path for the statistics run. Add a synthetic read test with known addresses/counts.
4. Count ROM reads by page (4 KiB) and exact ROM address in a compact bounded table. Consider keeping instruction-fetch and data-read counts separate if the selected mGBA path can identify them without ambiguity.
5. Keep counters in RAM during emulation; periodically snapshot aggregate counters and the current TAS frame/input cursor. Do not emit a raw line for every read.
6. Validate the Japanese ROM identity and TAS identity before accepting or resuming any run.
7. Ensure measurement is deterministic: same mGBA commit, options, BIOS, ROM, TAS, RTC/clock configuration and input schedule must reproduce the same frame cursor and cumulative counters.

Do not assume mGBA's public CLI supports the TAS file format directly. Inspect the actual TAS format and mGBA API. A small custom runner may be more reliable than piping controller input through a GUI.

### Resume / checkpoint requirements

A resume checkpoint must contain enough state to continue without replaying the completed TAS prefix:

- mGBA serialized savestate at a deterministic frame boundary.
- TAS identity hash and the exact next input/frame cursor.
- Total emulated frame count and any TAS segment/marker position.
- All cumulative page counters, address counters and overflow counters.
- Japanese ROM SHA-256; TAS SHA-256; mGBA commit; runner/config version; telemetry schema version.
- Relevant deterministic settings (BIOS identity, RTC/clock, core options and input policy).

Checkpoint writes must be atomic and self-validating. Write a new generation to a temporary path, include checksums, then publish the completed generation/manifest last. Never overwrite the only known-good checkpoint before the new one is verified.

For GitHub Actions, use **chunked deterministic jobs**: each completed chunk restores the previous checkpoint, runs a fixed number of TAS frames, emits the next checkpoint and aggregate counters as an immutable artifact, and records its completed frame range. If a job is interrupted mid-chunk, the next run resumes from the last completed chunk; only that chunk must be replayed. Use unique artifact names/generation IDs and validate ROM/TAS/emulator hashes before continuation. Do not rely solely on Actions cache as durable storage; caches can be evicted. Confirm artifact retention and storage budget for the expected TAS duration. If fully automatic continuation between workflow runs is desired, ensure the token used to dispatch the next run has the required workflow permissions; the default read-only `GITHUB_TOKEN` should not be assumed to trigger another workflow.

Before scaling to the full 100% run, prove save/load determinism with a short TAS: run N frames continuously, separately run K frames, checkpoint/restart, run N-K frames, and compare final savestate/game state and all counters. Repeat with an intentionally interrupted job to test the artifact discovery/resume path.

## 7. Suggested order of work

1. **Physical lazy build test.** Run `Picori-D1-LAZY.g3a` with the existing pak. Confirm startup passes the point where the old build reset and validate actual gameplay.
2. **Review parity-aware cache sizing.** Recompute per-parity common and room sets; decide how many even/odd frames to reserve for demand faults versus current-room and read-ahead pages.
3. **Add compact D1 fault telemetry.** Add raw TEA capture without moving existing assembly offsets; add saturating per-page and bounded exact fault-address counters; add a compact export/flush and tests.
4. **Implement bounded nearby-area read-ahead.** Trace safe transition points, consume room manifests, maintain current/next area queues and a per-parity reserve, and measure useful versus wasted prefetch.
5. **Add a pinned mGBA per-read instrumentation runner.** Count all Japanese ROM reads by page and exact address; test coverage against known reads; preserve small aggregate output.
6. **Build resumable TAS CI.** Add private-asset inputs, stable checkpoints, atomic artifact generations, restore validation, deterministic resume tests, and documented/manual resume controls.
7. **Use measured statistics to optimize PCPK layout.** Compare per-page/per-address counts, room membership and sequential locality. Generate candidate layouts, compare size/seek/read behavior, and prove all pages and offsets still round-trip. Keep the current format as the baseline until an independently validated new layout is ready.

## 8. Do not regress these constraints

- No eager full-baseline inflation at startup.
- No file I/O or logging inside the TLB-miss assembly handler.
- Preserve parity-correct frames and invalidate the old UTLB mapping before frame reuse.
- Do not let prefetch consume all frames; keep a per-parity demand reserve.
- Never claim first-touch logs are total access counts.
- Do not store per-access event traces when aggregate counters suffice.
- Do not put the Japanese ROM, copyrighted ROM-derived artifacts, or unapproved TAS payloads in the public repository.
- A passing emulator/host test is not a substitute for testing the lazy build on the physical fx-CG50.

## 9. Useful links and files

- [Working branch](https://github.com/HelaFaye/tmc/tree/wip/fxcg-pak-read-stress-isolation)
- [Draft PR #1](https://github.com/HelaFaye/tmc/pull/1)
- [Latest successful fx-CG50 emulator workflow](https://github.com/HelaFaye/tmc/actions/runs/46857508237)
- [D1 pager implementation](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/fxcg/fxcg_rom.c)
- [TLB miss/upcall assembly](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/fxcg/fxcg_tlbh.S)
- [ROM-touch first-touch instrumentation](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/port_rom_touch.c)
- [ROM data preparation guide](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/docs/fx-cg50-data-prep.md)
- [ROM page-pak builder](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/scripts/fxcg/build_page_pak.py)
- [Native build workflow with private ROM handling](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/.github/workflows/_build.yaml)
