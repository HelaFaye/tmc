# Handoff: fx-CG50 demand paging, telemetry, and resumable Japanese TAS collection

**Date:** 2026-12-02  
**Repository:** `HelaFaye/tmc`  
**Working branch:** `wip/fxcg-pak-read-stress-isolation`  
**CI-tested PR snapshot:** `4b722bf09d10b38ca068a50fe609097b20835e1a` (implementation/test changes remain at `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`; documentation-only commits `a740ddc36ffca197f40cee209b9e1ea2043c40b1` and `b0526fe143833f6cab29e37ef8e340a1b020d5bb` subsequently refreshed the handoff and progress log)  
**Draft PR:** [#1 — fx-CG50: demand-page ROM data with a CLOCK cache](https://github.com/HelaFaye/tmc/pull/1)

This handoff records the current implementation, hardware evidence, outstanding risks, and the next engineering phases. It deliberately distinguishes what is implemented from what is only designed.

## Engineer continuation handoff — current head `b97d7dbe089b2441ba4597dc1cdf70ad7ba41808`

**Repository:** `HelaFaye/tmc`  
**Branch:** `wip/fxcg-pak-read-stress-isolation`  
**PR:** [#1](https://github.com/HelaFaye/tmc/pull/1), open and draft  
**Previous verified implementation baseline:** `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`  
**Latest commits after that baseline:** documentation refreshes, then emulator test-harness changes `205501669e638957ef27d74a3c740816fcddce45` and `b97d7dbe089b2441ba4597dc1cdf70ad7ba41808`. The latter two modify only the test-only Casio emulator harness/workflow, not the calculator pager implementation.

### Where the project stands

The D1 pager and PCPK demand reader are implemented behind the opt-in `TMC_FXCG_D1_PAGER` build option. The default calculator build remains fail-closed. The 352-frame cache is parity split (176 even / 176 odd), uses CLOCK replacement, and no longer eagerly inflates/pins the 280-page baseline. Nonresident page misses run the aligned file read and DEFLATE in the normal-context upcall; the TLB-miss handler itself does not perform I/O or decompression.

Current confirmed evidence:
- [mGBA tooling run 46896525377](https://github.com/HelaFaye/tmc/actions/runs/46896525377) passed on current head. Earlier same-project run [46890987654](https://github.com/HelaFaye/tmc/actions/runs/46890987654) also passed the synthetic runtime `GBALoadMultiple()` counter test.
- [Emulator run 46890987802](https://github.com/HelaFaye/tmc/actions/runs/46890987802) passed the ordinary Picori smoke test, P2 SR readback, eight synthetic pager stages, eight PCPK-backed stages, missing-pak fail-closed, host CLOCK regression and hardware add-in build. PCPK measurements: 3,607 file reads / 6,391,180 bytes; 3,092 fetches; 3,084 evictions and invalidations; 3,091 upcalls; zero register mismatches.
- [Big-endian host build 46890987857](https://github.com/HelaFaye/tmc/actions/runs/46890987857) passed compile/link. Private-ROM runtime frame parity was not run.
- [Multi-platform run 46890987928](https://github.com/HelaFaye/tmc/actions/runs/46890987928) completed: Android, Linux x86_64/ARM64, Windows x86_64/ARM64 and macOS x86_64 passed; macOS ARM64 was intentionally cancelled. The aggregate workflow conclusion is cancelled solely because of that excluded lane.
- Latest hardware artifact currently available and checksum-verified is [15610165432](https://github.com/HelaFaye/tmc/actions/runs/46890987802/artifacts/15610165432): `D1-PAGER-PROBE.g3a` SHA-256 `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603`; `Picori-D1-LAZY.g3a` SHA-256 `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`. A newer hardware artifact may be produced by run 46896525754 when its build finishes; use it if present, and independently verify its manifest before distributing it.

### Important diagnostic status: not fixed yet

The emulator logs `Invalid memory read at fffff004` after the D1 result. The warning was at PC `003003f8` in the synthetic probe and `003003fa` in the PCPK and missing-pak probes.

Commit `205501669e638957ef27d74a3c740816fcddce45` added an interpreter-loop guard that returns from `runIterationsCPU()` when `mmuWindowActive && mmuDone`. However, [run 46895019508](https://github.com/HelaFaye/tmc/actions/runs/46895019508) still showed the invalid read; the guard must not be claimed as a fix.

The false-green cause was identified: the workflow piped emulator stdout through `tee`, but did not redirect stderr. The warning was consequently absent from the artifact text files that the `grep` assertion checked. Commit `b97d7dbe089b2441ba4597dc1cdf70ad7ba41808` redirects both streams (`2>&1 | tee`) for synthetic, PCPK and missing-pak tests, and splices a targeted `D1_EMU_INVALID_READ` trace into the copied emulator's `readMemory()` path for address `0xfffff004`. It records the instruction PC/word, SR, r0-r5 and PR. It keeps a hard CI assertion that rejects the warning.

At handoff time, [run 46896525754](https://github.com/HelaFaye/tmc/actions/runs/46896525754) is still in progress. Its emulator job was building the toolchain; the mGBA run passed, big-endian and multi-platform runs were still in progress. The diagnostic fix is therefore **unverified**.

### Exact next steps

1. **Finish run 46896525754 first.** Inspect job conclusion and download both report artifacts: `fxcg50-d1-pager-emulator-report` and `fxcg50-d1-pak-emulator-report`. Confirm the warning is actually absent from the combined output. If the workflow fails, extract the `D1_EMU_INVALID_READ instruction_pc=... instruction=...` line and keep the report artifact (the upload steps use `if: always()`).
2. **Trace the SH-4 instruction, do not suppress it.** Use the emitted instruction word and PC to identify the instruction in the pinned emulator's decoder. Cross-check the guest code around the reported PC using the linked SH-4 ELF/disassembly from the toolchain build. Determine whether the CPU is performing an unexpected load from the write-only completion port, whether an SH-4 opcode is decoded incorrectly, or whether the test completion stub/compiler output is wrong. The C helper `EmuDone()` writes `*(volatile uint32_t *)0xfffff004 = code` and then spins; the emulator intercepts that address only in `mmuSpecialWrite()`. Check whether the memory write hook is reached and whether `mmuDone` becomes nonzero before the invalid read. Do not add a guessed read value merely to turn CI green.
3. **Re-run all three emulator paths after the fix:** synthetic pages, PCPK-backed I/O and missing-pak rejection. Require all eight stage PASS lines, `REGS_MISMATCH_MASK=0000`, expected done codes (0 for PASS, 1 for missing pak), nonzero PCPK reads, and no invalid read diagnostic.
4. **Physical fx-CG50 remains the primary product gate.** Use the newest checksum-verified `fxcg50-d1-pager-hardware` artifact. Run `D1-PAGER-PROBE.g3a` first on OS 3.20.0202; retrieve `/D1-PAGER.TXT`; require all eight stages and zero register mismatch. Only then run `Picori-D1-LAZY.g3a` with the same valid `/Picori.pak`; retrieve `/PICORI.LOG`. Check deferred baseline (`baseline deferred count=280; pages inflate on demand`), `Port_LoadRom done`, title/file select, starting room, room changes, doors/warps, repeated room visits and a longer uninterrupted session. Record resets, stalls, missing pages and frame continuity. Emulator PASS is not hardware validation.
5. **Do not start Phase 2/ESP32 integration yet.** Keep focus on making the stand-alone calculator game reliable. After physical stability, measure cold-page miss latency and frame overruns; implement bounded room-manifest read-ahead only if measurement justifies it. Recompute parity-aware cache reserve/working-set needs from accepted manifests before tuning cache sizes.
6. **Resume TAS telemetry only when the inputs exist.** The public files 637852173689250849 (18,653 frames) and 637849923224841720 (19,043 frames) are opening segments, not full 100% movies. A verified Japanese 100% BK2 + manifest, private Japanese ROM access, `ASSETS_TOKEN`/`ASSETS_REPO`, and `TAS_CHECKPOINT_KEY` are still needed. Cross-run automatic continuation requires both TAS workflow definitions on default branch `master`. After that, prove uninterrupted-vs-split final state and counter equality and force an interrupted Actions run to test restoration. Native TMC replay uses `TMC_TAS_INPUT_FILE` plus `TMC_ROM_TOUCH_LOG`; compare functional milestones, but remember the native logger is first-touch coverage, not frequency telemetry.
7. **Keep PR #1 draft.** Do not merge or disable fail-closed defaults until physical pager/gameplay evidence is recorded and the emulator diagnostic has a real explanation.

## Latest catch-up (2026-12-02)

The last implementation/test commit remains `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`. At the start of this catch-up the PR head was `3b48446c22b77b54b423022dd1bd1027c96925c2`; the nine commits between them changed only the progress log and handoff. This refresh is documentation-only; no implementation, assembly, test or workflow changes were made.

Current-head CI:

- [mGBA ROM-read statistics](https://github.com/HelaFaye/tmc/actions/runs/46890987654): passed, including the synthetic `GBALoadMultiple()` counter test.
- [Big-endian host compile/link](https://github.com/HelaFaye/tmc/actions/runs/46890987857): passed. Runtime frame comparison against the private ROM was not run.
- [fx-CG50 emulator and hardware build](https://github.com/HelaFaye/tmc/actions/runs/46890987802): passed normal smoke, P2 SR, all eight synthetic and PCPK D1 stages, missing-pak fail-closed, host CLOCK cache regression and hardware builds.
- [Multi-platform CI](https://github.com/HelaFaye/tmc/actions/runs/46890987928): completed. Android, Linux x86_64/ARM64, Windows x86_64/ARM64 and macOS x86_64 succeeded. macOS ARM64 was intentionally cancelled, so GitHub reports the aggregate run as cancelled even though every configured deliverable lane passed.
- Fresh hardware artifact: [`fxcg50-d1-pager-hardware`, artifact 15610165432](https://github.com/HelaFaye/tmc/actions/runs/46890987802/artifacts/15610165432). Independently verified binary SHA-256: `D1-PAGER-PROBE.g3a` = `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603`; `Picori-D1-LAZY.g3a` = `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`.

The PCPK emulator run again reported 3,607 file reads / 6,391,180 bytes, 3,092 page fetches, 3,084 evictions and invalidations, 3,091 upcalls, zero register mismatches and `RESULT=PASS`. The missing-pak negative test still rejects initialization as expected. These tests do not establish physical calculator filesystem stability.

The emulator's `Invalid memory read at fffff004` warning reproduced in the new run: PC `003003f8` for the synthetic test and PC `003003fa` for PCPK and missing-pak tests. It occurs after the probe's result line and before the harness prints its done code. Successful cases still exit with code 0 and the negative case with code 1. The harness currently handles writes to the done port; the exact guest instruction that reads this address has not yet been identified. Keep this as an unresolved harness issue, not a proven benign warning.

### Current next action

The highest-value next test is still the physical calculator, not more synthetic emulator stress. Run the fresh `D1-PAGER-PROBE.g3a` first. Only if its report has all eight PASS stages and zero register mismatch should `Picori-D1-LAZY.g3a` be run against the same valid `/Picori.pak`. Capture `/D1-PAGER.TXT` and `/PICORI.LOG`, and record whether startup reaches `rom: baseline deferred count=280; pages inflate on demand` and `Port_LoadRom done`, then exercise title/file selection, room transitions, doors/warps, repeated visits and a longer session.

After that hardware gate, investigate the emulator done-port read. For the TAS campaign, opening fixtures remain only smoke inputs; full-game statistics still require a verified Japanese 100% BK2/manifest and private-ROM credentials. The workflow-run supervisor is not active until both TAS workflow definitions are on the repository's default branch.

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
- Implementation head: `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`
- Draft PR: [#1](https://github.com/HelaFaye/tmc/pull/1), base `fx-cg50`.

### Latest verification at PR head `4b722bf`

- **mGBA ROM-read statistics:** passed on the current PR head in [run 46887511751](https://github.com/HelaFaye/tmc/actions/runs/46887511751). Instrumentation patch application, pinned mGBA build, BK2 parser/qualification tests, encrypted-checkpoint round trip and tamper rejection, continuation-planner tests, and the synthetic-ROM `GBALoadMultiple()` runtime counter test all passed. Runtime self-test: `ROM-STATS-SELF-TEST=PASS reads=3 pages=2 exact_addresses=2 mirror_aliases=1`.
- **Big-endian host compile/link:** passed on the current PR head in [run 46887511764](https://github.com/HelaFaye/tmc/actions/runs/46887511764). Little-endian i686 and big-endian PowerPC host programs both built and linked from 655 source files. Private-ROM frame comparison remained skipped because `ASSETS_TOKEN`/`ASSETS_REPO` are not configured; this is compile/link evidence, not runtime frame parity.
- **fx-CG50 emulator and hardware build:** passed on the current PR head in [run 46887511830](https://github.com/HelaFaye/tmc/actions/runs/46887511830). It completed normal Picori boot, P2 SR readback, all eight D1 pager stages, the D1 PCPK/file-I/O probe, the missing-pak fail-closed check, host CLOCK replacement regression, and both hardware add-in builds.
- **Latest hardware artifact:** [download `fxcg50-d1-pager-hardware`](https://github.com/HelaFaye/tmc/actions/runs/46887511830/artifacts/15610165432). It contains `D1-PAGER-PROBE.g3a`, `Picori-D1-LAZY.g3a`, and `SHA256SUMS`. Independently checked SHA-256: probe `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603`; lazy gameplay add-in `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`.
- **Current PR-head emulator PCPK result:** the synthetic pak run passed all eight stages, with `fs_reads=3607`, `fs_bytes=6391180`, `fetches=3092`, `evictions=3084`, `invalidations=3084`, `upcalls=3091`, and `REGS_MISMATCH_MASK=0000`. The no-pak run failed initialization as expected. This is emulator-path coverage only; the physical OS filesystem is not validated by it. The raw emulator report also emits `Invalid memory read at fffff004` on the test-only completion-port path before `D1_EMU_DONE_CODE=0`; the run still returns success, but the exact read has not yet been traced and remains a harness cleanup item.
- **Multi-platform CI:** [run 46887511876](https://github.com/HelaFaye/tmc/actions/runs/46887511876), attempt 2, passed Android, Linux ARM64, Linux x86_64, Windows x86_64, Windows ARM64 and macOS x86_64. macOS x86_64's first attempt had a transient exit `-11` during a redundant second `xmake build -y tmc_pc` invocation after the target had already linked; its job-only retry completed the build and uploaded artifact [15609205806](https://github.com/HelaFaye/tmc/actions/runs/46887511876/artifacts/15609205806). macOS ARM64 is intentionally cancelled by the matrix strategy. The workflow run's overall `cancelled` conclusion is due to that excluded lane; all configured deliverable lanes passed. Xmake remains pinned at v3.0.8.
- **Physical fx-CG50 validation** of the lazy build remains outstanding. Run the latest `D1-PAGER-PROBE.g3a` first, then `Picori-D1-LAZY.g3a` with the same `/Picori.pak`; confirm the baseline is deferred, startup reaches `Port_LoadRom done`, and verify room transitions, warps, repeated visits and longer sessions.
- **TAS campaign:** the two public TASVideos inputs are opening clips, not full 100% runs. A verified Japanese 100% BK2 and private manifest/ROM are still needed. Split-run state/counter equality, real interrupted Actions recovery, and native-port replay comparison remain unproven. The two TAS workflows are on this branch but absent from default branch `master`, so automatic cross-run continuation is not yet active.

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

## 5. Statistics: distinguish access frequency from residency faults

The measurement plan has two separate sources.

**mGBA logical ROM-read frequency.** The new pinned mGBA patch and runner
count:
- saturating 32-bit reads per 4 KiB ROM page;
- saturating 32-bit reads per exact ROM read-start address;
- total reads and saturation updates.

The exact-address table occupies 64 MiB in the mGBA process; checkpoints
serialize only nonzero addresses. There is no event trace, timestamp or
per-access disk write. Cartridge mirror aliases normalize to one physical ROM
offset.

The mGBA counter patch is schema v2 and records **cartridge data reads only**:
GBALoad8/16 use their scalar hooks. The 32-bit read hook is inside the shared
`LOAD_CART` macro, used by both GBALoad32 and GBALoadMultiple's ARM
block-transfer loop; it therefore counts scalar 32-bit loads and each word
read by LDM. DMA source reads route through the CPU's load16/load32 handlers.
ARM/Thumb instruction fetches are excluded. The runner disables mGBA
idle-loop analysis so speculative ROM lookahead does not pollute the profile.
Counts are logical emulated memory-read starts, not physical GBA bus
micro-operations. The v2 runner rejects v1 checkpoints created under the
former mixed instruction/data semantics.

**D1 calculator residency faults.** Fxcg_RomServiceFault runs on a TLB miss
for a nonresident page. A resident page can be read many times without
another fault. The calculator's existing FxcgRomStats remains aggregate
(fetches, evictions, invalidations, upcalls); the proposed per-page and
per-address D1 fault tables and durable export are still future work.
port_rom_touch.c is also different: it records first touch by page, not
frequency. Never merge these three measurement semantics.

## 6. Japanese-ROM TAS and resumable CI

### Supplied TASVideos fixtures

The improved opening movie is TASVideos file
637852173689250849: 18,653 frames (5:12.302), ending at the Vaati cutscene.
The earlier file 637849923224841720 contains 19,043 frames (5:18.831) and is
the predecessor first-five-minute version.

**Neither file is a full 100% TAS.** The parser accepts them only with
scope opening-segment, goal glitchless-opening, status published, matching
TASVideos file ID and exact published frame count. Full-run inputs still
require scope full-run, goal 100% and status verified. Do not relabel either
clip as full-game coverage.

### Implemented tooling

- tools/mgba-rom-stats/patch_mgba.py: pinned instrumentation for mGBA commit
  134f58970928c8459f628e931f8ce00e70c4912f.
- tools/mgba-rom-stats/runner.c: deterministic BK2 input runner, cumulative
  page/address counters, savestate load/save and signal-aware checkpointing.
- tools/mgba-rom-stats/parse_bk2.py: archive/header/ROM identity checks,
  key-mask conversion and explicit full-run/opening-segment scopes.
- tools/mgba-rom-stats/checkpoint_crypto.py: AES-256-GCM encrypted checkpoint
  bundles and payload integrity checks.
- tools/mgba-rom-stats/continue_run.py: selects the next run's resume artifact,
  refuses silent frame-zero restart when a parent checkpoint is missing and
  bounds no-progress retries.
- scripts/fxcg/test_mgba_tas.py and tools/mgba-rom-stats/test_continue_run.py:
  parser qualification and continuation-planner regression tests.
- .github/workflows/mgba-romstats-ci.yml: applies/builds pinned mGBA and runs
  parser, checkpoint, continuation and counter self-tests.
- .github/workflows/mgba-jp-100tas-stats.yml: runs a private full-run movie
  or one of the supplied opening clips and uploads only encrypted checkpoint
  payloads plus non-sensitive continuation metadata.
- .github/workflows/mgba-jp-100tas-continuation.yml: workflow_run supervisor
  that starts the next TAS job on a fresh runner.
- port/port_bios.c::Port_TasReplay_Apply and src/main.c: native PC-port feeder
  for normalized BK2 masks, guarded out of the fx-CG50 build.

The instrumentation patch excludes opcode fetches from the v2 data profile.
The existing 32-bit ROM hook is inside the shared LOAD_CART macro, called by
both GBALoad32 and GBALoadMultiple. This counts scalar 32-bit loads plus every
word read by ARM block-transfer instructions. DMA uses the scalar load16/
load32 handlers. The pinned mGBA patch applies and builds in CI. The focused
synthetic-ROM runtime test now invokes GBALoadMultiple and verifies exactly
one count for each of three loaded word addresses; this is part of the passing
mGBA collector self-test.

### Automatic interruption and resume

The TAS runner checkpoints cumulative counters, mGBA state and the exact next
input-frame cursor. On SIGINT/SIGTERM it finishes the current emulated frame
and writes a coherent checkpoint. The TAS workflow's always-run steps encrypt
and upload the latest checkpoint. After the workflow completes, the separate
workflow_run supervisor downloads and authenticates that checkpoint and
dispatches a new TAS workflow run with its run ID as resume_run_id. If the
interrupted job did not publish a new artifact, the supervisor falls back to
the previous run's last authenticated checkpoint. No-progress retries are
bounded.

A forcibly lost runner host cannot upload volatile state. The successor can
resume only from the most recent successfully uploaded checkpoint, which may
be earlier than the point of host loss. The workflow does not claim otherwise.

**Default-branch prerequisite:** GitHub activates workflow_run listeners and
workflow_dispatch workflows only when their definitions are on the repository
default branch (master). This development branch and PR target fx-cg50.
Automatic cross-run continuation is not active until both TAS workflow files
are also present on master. The supervisor uses GITHUB_TOKEN with Actions
write permission to start the successor workflow.

Required repository configuration:
- variable ASSETS_REPO pointing to the private Japanese-ROM assets repository;
- secret ASSETS_TOKEN with read access to those assets;
- secret TAS_CHECKPOINT_KEY containing a random 32-byte AES-256 key encoded as
  64 hexadecimal characters;
- baserom_jp.gba in the private assets repository with SHA-1
  6c5404a1effb17f481f352181d0f1c61a2765c5d.

### What the mGBA run does not prove

The BK2 runner executes the original Japanese ROM in mGBA, not the TMC
native PC port or fx-CG50 build. The normalized input now has a native PC
replay seam: set TMC_TAS_INPUT_FILE=inputs.bin to write the active-low
KEYINPUT mask immediately before ReadKeyInput(), bypassing the deferred SDL
edge cache. Combine with TMC_ROM_TOUCH_LOG to capture native page first-touch
coverage. This is not an exact native-address or
per-read frequency counter; functional/game-state milestone comparison in
CI remains outstanding. Physical fx-CG50 lazy-pager validation is a separate
hardware gate.

### Completed since the previous handoff

- Added and passed the focused mGBA runtime test for the real
  `GBALoadMultiple()` block-transfer handler.
- Corrected the big-endian workflow's invalid YAML step name by quoting the
  colon-containing scalar (`9162ce1`).
- Fixed the endian host harness's missing boot-log lifecycle functions
  (`77c36da`); the push workflow now builds and links both 32-bit host
  variants from 655 source files.
- Passed current-head mGBA collector CI, including the runtime counter test.
- Kept the previously verified emulator and hardware artifact results, with
  a fresh current-head emulator run under way.
- Corrected schema-v2 telemetry semantics and CI status in the progress log.

### Required next verification

1. **Physical fx-CG50 test (highest priority):** download the current [hardware artifact](https://github.com/HelaFaye/tmc/actions/runs/46887511830/artifacts/15610165432), install `D1-PAGER-PROBE.g3a` first, then `Picori-D1-LAZY.g3a`, using the same `/Picori.pak`. Confirm the log reports `baseline deferred`, reaches `Port_LoadRom done`, and sustains room transitions, warps, repeated visits and longer gameplay sessions. Capture `/PICORI.LOG`, resets and visible stalls.
2. **Big-endian runtime parity:** compile/link now passes on the PR head. Obtain approved private asset credentials/ROM in CI to run title, intro and gameplay frame comparisons under QEMU; do not interpret the current no-ROM skip as runtime parity.
3. **TAS fixture execution:** download and replay the improved 18,653-frame opening fixture; retain the 19,043-frame predecessor as a comparison. The private Japanese ROM is required even for this smoke fixture.
4. **Checkpoint determinism:** compare an uninterrupted N-frame run with K frames + checkpoint/restore + N-K frames. Final savestate, cursor, page counters, exact-address counts and total reads must match.
5. **Real interrupted-workflow continuation:** test on a fresh runner, including parent-checkpoint fallback. Both TAS workflow files are still absent from default branch `master`; automatic successor dispatch is not active until they are installed there.
6. **Full-game coverage:** obtain a genuinely verified Japanese 100% BK2 and matching private manifest.
7. **Native-port replay comparison:** run the native PC port with `TMC_TAS_INPUT_FILE` and `TMC_ROM_TOUCH_LOG`; compare gameplay milestones and first-touch coverage against mGBA.
8. **Measured layout optimization:** use accepted measurements to evaluate read-ahead, cache retention, room clustering and PCPK page order. Do not alter storage layout until candidates round-trip and benchmark correctly.

## 8. Do not regress these constraints

- No eager full-baseline inflation at startup.
- No file I/O or logging inside the TLB-miss assembly handler.
- Preserve parity-correct frames and invalidate the old UTLB mapping before frame reuse.
- Do not let prefetch consume all frames; keep a per-parity demand reserve.
- Never claim first-touch logs are total access counts.
- Do not store per-access event traces when aggregate counters suffice.
- Do not merge mGBA per-read access counts with D1 page faults or first-touch logs.
- Do not treat an mGBA reference run as execution of the native TMC port.
- Do not put the Japanese ROM, copyrighted ROM-derived artifacts, or unapproved TAS payloads in the public repository.
- A passing emulator/host test is not a substitute for testing the lazy build on the physical fx-CG50.

## 9. Useful links and files

- [Working branch](https://github.com/HelaFaye/tmc/tree/wip/fxcg-pak-read-stress-isolation)
- [Draft PR #1](https://github.com/HelaFaye/tmc/pull/1)
- [Latest successful emulator/hardware build](https://github.com/HelaFaye/tmc/actions/runs/46887511830)
- [D1 pager hardware artifact](https://github.com/HelaFaye/tmc/actions/runs/46887511830/artifacts/15610165432)
- [Current mGBA telemetry CI](https://github.com/HelaFaye/tmc/actions/runs/46887511751)
- [Current big-endian compile/link CI](https://github.com/HelaFaye/tmc/actions/runs/46887511764)
- [Current multi-platform CI](https://github.com/HelaFaye/tmc/actions/runs/46887511876)
- [Current-head emulator/hardware CI](https://github.com/HelaFaye/tmc/actions/runs/46887511830)
- [D1 pager implementation](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/fxcg/fxcg_rom.c)
- [TLB miss/upcall assembly](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/fxcg/fxcg_tlbh.S)
- [ROM-touch first-touch instrumentation](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/port/port_rom_touch.c)
- [ROM data preparation guide](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/docs/fx-cg50-data-prep.md)
- [ROM page-pak builder](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/scripts/fxcg/build_page_pak.py)
- [Native build workflow with private ROM handling](https://github.com/HelaFaye/tmc/blob/wip/fxcg-pak-read-stress-isolation/.github/workflows/_build.yaml)