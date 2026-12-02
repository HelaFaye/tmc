# fx-CG50 port: progress log

What has been done, measured and decided, newest first. The plan is in
[`fx-cg50-port-plan.md`](fx-cg50-port-plan.md). The D1 refill constraints,
startup working-set finding and test sequence are in
[`fx-cg50-d1-paging-spike.md`](fx-cg50-d1-paging-spike.md). Update this file
with every step that changes what is known.

### 2026-12-02: completion-port diagnostic follow-up

The test-only emulator reported `Invalid memory read at fffff004` after D1 probe completion. The first attempted mitigation added a guard at the start of `runIterationsCPU()` to stop guest instruction execution once `mmuDone` is set (commit `205501669e638957ef27d74a3c740816fcddce45`). **That did not resolve the observed warning.** Run [46895019508](https://github.com/HelaFaye/tmc/actions/runs/46895019508) still produced it in the raw emulator job output and in the synthetic, PCPK and missing-pak reports I downloaded. Its warning checks were a false green because the shell pipeline teed stdout only and did not include the diagnostic stream.

Follow-up commit `b97d7dbe089b2441ba4597dc1cdf70ad7ba41808` now:
- redirects both stdout and stderr through `tee` for all three D1 emulator modes;
- adds a targeted `D1_EMU_INVALID_READ` trace at the upstream emulator's invalid-read site when the address is `0xfffff004`, recording instruction PC, instruction word, SR, r0-r5 and PR;
- keeps the workflow assertion that rejects the invalid read, now against the combined output.

**Verification of this follow-up is pending.** Current-head runs at the time of this update:
- [Emulator run 46896525754](https://github.com/HelaFaye/tmc/actions/runs/46896525754): in progress, building the pinned fxSDK/toolchain image.
- [mGBA tooling run 46896525377](https://github.com/HelaFaye/tmc/actions/runs/46896525377): passed.
- [Big-endian host check 46896525468](https://github.com/HelaFaye/tmc/actions/runs/46896525468): in progress.
- [Multi-platform CI 46896525962](https://github.com/HelaFaye/tmc/actions/runs/46896525962): in progress; macOS ARM64 is the intentionally cancelled matrix lane.

Do not mark the emulator diagnostic fixed until run 46896525754 proves that the trace/assertion behaves as intended. If the diagnostic remains, inspect the emitted instruction word and register snapshot and trace the actual SH-4 access path. Do not invent a read value for the write-only port. The previous successful artifact remains [15610165432](https://github.com/HelaFaye/tmc/actions/runs/46890987802/artifacts/15610165432), with verified probe SHA-256 `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603` and lazy game SHA-256 `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`.

### 2026-12-02: catch-up from the last implementation commit

The last implementation/test commit is `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`. At the start of this catch-up the PR head was `3b48446c22b77b54b423022dd1bd1027c96925c2`; comparing those revisions showed nine documentation-only commits touching only this progress log and the engineering handoff. This refresh is documentation-only as well; no implementation source, assembly, tests, or workflow files changed after the implementation baseline.

Current-head verification:

- mGBA ROM-read statistics and the synthetic `GBALoadMultiple()` runtime counter test passed in [run 46890987654](https://github.com/HelaFaye/tmc/actions/runs/46890987654).
- Big-endian/little-endian host compile/link passed in [run 46890987857](https://github.com/HelaFaye/tmc/actions/runs/46890987857). This is compile/link evidence; the private-ROM frame-comparison lane remains unavailable without `ASSETS_TOKEN`/`ASSETS_REPO`.
- The emulator workflow passed in [run 46890987802](https://github.com/HelaFaye/tmc/actions/runs/46890987802): normal Picori smoke test, P2 SR readback, all eight synthetic D1 pager stages, all eight PCPK-backed stages, expected missing-pak rejection, host CLOCK cache regression, and hardware add-in builds.
- The PCPK emulator measurements were unchanged: `fs_reads=3607`, `fs_bytes=6391180`, `fetches=3092`, `evictions=3084`, `invalidations=3084`, `upcalls=3091`, `REGS_MISMATCH_MASK=0000`, `RESULT=PASS`. These are emulator/host measurements, not physical fx-CG50 measurements.
- The latest emulator run reproduced `Invalid memory read at fffff004`: PC `003003f8` after the synthetic probe, and PC `003003fa` after both the PCPK and missing-pak probes. The successful paths still report `D1_EMU_DONE_CODE=0`; the expected negative path reports `1`. The warning is after the probe result and before the harness reports completion. Its exact guest instruction/source is unresolved; do not silently classify it as harmless.
- Fresh hardware artifact [15610165432](https://github.com/HelaFaye/tmc/actions/runs/46890987802/artifacts/15610165432) contains `D1-PAGER-PROBE.g3a`, `Picori-D1-LAZY.g3a`, and `SHA256SUMS`. I downloaded the archive and independently verified both files: probe `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603`; lazy gameplay add-in `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`.
- Current multi-platform CI [run 46890987928](https://github.com/HelaFaye/tmc/actions/runs/46890987928) is complete. Android, Linux x86_64/ARM64, Windows x86_64/ARM64 and macOS x86_64 all passed. macOS ARM64 was intentionally cancelled by the matrix strategy; this explains the overall workflow conclusion `cancelled`, not a failure in a configured deliverable lane.

**Next steps, in order:**

1. Physical fx-CG50 validation: run the fresh `D1-PAGER-PROBE.g3a` first, then `Picori-D1-LAZY.g3a`, using the same valid `/Picori.pak`. Retrieve `/D1-PAGER.TXT` and `/PICORI.LOG`; check deferred baseline, `Port_LoadRom done`, title/file-select entry, room transitions, warps, repeated visits and a longer uninterrupted session.
2. Trace the `0xfffff004` emulator read to its guest instruction and decide whether to stop the interpreter immediately after the done-port write or fix the guest/harness contract. Do not add a fake read value merely to suppress the warning.
3. Resume TAS work only with its missing inputs/configuration: a verified Japanese 100% BK2 + manifest, private Japanese ROM access, checkpoint key, and default-branch installation of both workflow files before relying on automatic cross-run continuation. Opening clips are smoke fixtures, not full-game coverage.
4. After physical pager stability, collect frame-stall/cold-miss measurements. Only then design bounded room-manifest read-ahead and parity-aware cache reserve tuning.

### 2026-12-02: PR-head verification refresh

The source/test implementation remains at `77c36da8658b94ae6398a9ebd1fd0dd80db66d72`; CI-tested PR snapshot `4b722bf09d10b38ca068a50fe609097b20835e1a` was followed by documentation-only commits `a740ddc36ffca197f40cee209b9e1ea2043c40b1` and `b0526fe143833f6cab29e37ef8e340a1b020d5bb` refreshing the handoff and this log.

Verified on the current PR head:

- mGBA collector and the synthetic-ROM `GBALoadMultiple()` runtime counter test passed in [run 46887511751](https://github.com/HelaFaye/tmc/actions/runs/46887511751).
- Little-endian i686 and big-endian PowerPC host compile/link passed in [run 46887511764](https://github.com/HelaFaye/tmc/actions/runs/46887511764), each using 655 source files. Private-ROM frame comparison was skipped because `ASSETS_TOKEN`/`ASSETS_REPO` are not configured; no runtime frame-parity claim is made.
- The PR-head emulator and hardware build passed in [run 46887511830](https://github.com/HelaFaye/tmc/actions/runs/46887511830). It passed Picori boot, P2 SR readback, all eight D1 pager stages, D1 PCPK/file-I/O, missing-pak fail-closed, host CLOCK replacement regression, and hardware add-in builds.
- The emulator PCPK report recorded 3,607 filesystem reads / 6,391,180 bytes, 3,092 page fetches, 3,084 evictions and invalidations, 3,091 upcalls, zero register mismatches, and `RESULT=PASS`. The missing-pak case failed initialization as expected. These values describe the emulator's synthetic pak test, not physical-calculator I/O. The raw emulator report also emits `Invalid memory read at fffff004` on the test-only completion-port path before `D1_EMU_DONE_CODE=0`; the run still returns success, but the exact read has not yet been traced and remains a harness cleanup item.
- Current hardware artifact [15607987074](https://github.com/HelaFaye/tmc/actions/runs/46887511830/artifacts/15607987074) contains `D1-PAGER-PROBE.g3a` and `Picori-D1-LAZY.g3a`. The SHA-256 values in its manifest were independently checked: probe `86a8ac93d785b95ef9890e29b5d35f4fb98b5aaa593aac06c97dd5ea2adb5f1e`; lazy gameplay binary `221f2cfcb4f35685bbf12305146d9feb0bf8abfcabb17478c038e8517c3f5569`.
- Multi-platform run [46887511876](https://github.com/HelaFaye/tmc/actions/runs/46887511876), attempt 2, passed Android, Linux ARM64, Linux x86_64, Windows x86_64, Windows ARM64 and macOS x86_64. macOS x86_64's first attempt had a transient exit `-11` on a redundant second `xmake build -y tmc_pc` invocation after the target had already linked; the job-only retry passed and uploaded artifact [15609205806](https://github.com/HelaFaye/tmc/actions/runs/46887511876/artifacts/15609205806). macOS ARM64 was intentionally cancelled by the matrix strategy. The workflow's overall `cancelled` conclusion is due to that excluded lane; all configured deliverable lanes passed. Xmake remains pinned at v3.0.8.

Physical lazy-pager gameplay remains untested. Use the current hardware artifact on the fx-CG50, with `D1-PAGER-PROBE.g3a` first and `Picori-D1-LAZY.g3a` second, both against the same `/Picori.pak`. The mGBA TAS campaign also remains blocked on private Japanese ROM/TAS assets and real resume-determinism testing.

## Status

| Phase | State |
|---|---|
| 0. Measure and set up | ROM working set measured (590 validated rooms); SH-4 toolchain and 623/623 source compile verified; code size measured (about 1.0 MB); upper 3,200 KiB DRAM passed RAMCheck v2 on OS 3.20.0202. Device I/O/baud measurements and the D7 RAM-loader spike remain open; corrected PCPK rebuild remains pending |
| 1. The game on the calculator | **Current focus.** D1 demand paging and per-parity CLOCK replacement are implemented. Synthetic and PCPK emulator probes, missing-pak fail-closed, host CLOCK regression and hardware builds pass; latest evidence is run 46890987802. Fresh physical-test artifact 15610165432 is checksum-verified, but physical calculator gameplay and OS filesystem stability remain untested. Default build remains fail-closed; D1 is opt-in. Big-/little-endian host compile/link pass; private-ROM frame parity remains unavailable. Room `0x8a:0x02` remains open. |
| 2. Launcher and ESP32 preloading | Link library and preload simulation done (fxLauncher `lib/cglink`); firmware and launcher not started, deliberately deferred until Phase 1 is playable |
| 3-6 | Not started |

### 2026-12-02: TAS measurement and native replay implementation

The mGBA statistics format is now v2 and measures original GBA cartridge
**data reads only**. The pinned patch no longer instruments ARM/Thumb opcode
fetches and now includes scalar loads, ARM block-transfer words through
LOAD_CART, and DMA source reads routed through the CPU's load handlers. The
runner's progress format and stats-schema check were advanced,
so v1 mixed instruction/data checkpoints cannot be reused as data-only
profiles. The BK2 input manifest records these read semantics.

A focused runtime test now calls the pinned mGBA `GBALoadMultiple()`
implementation against a synthetic ROM, then checks that three selected
registers receive their expected words and that each aligned start address
(`0x100`, `0x104`, and `0x108`) is counted exactly once. The corrected
test and complete mGBA collector self-test pass in CI run
[46886345729](https://github.com/HelaFaye/tmc/actions/runs/46886345729).

A native PC-port replay feeder was added at the main loop's ReadKeyInput()
boundary. It consumes normalized little-endian uint16 key masks from
TMC_TAS_INPUT_FILE, writes the active-low KEYINPUT register directly before
the poll, and rejects malformed streams or conflicting TMC_TEST_INPUT.
This avoids the port's deferred SDL edge cache and a one-frame input shift. The native replay can use TMC_ROM_TOUCH_LOG to record
first-touch page coverage; this logger is not a total frequency or
exact-address counter. The feeder is compiled out of TMC_EMBEDDED/fx-CG50
builds.

The TASVideos files remain opening-segment fixtures (18,653 and 19,043
frames), not 100% movies. The tooling and native replay path are implemented,
but the private Japanese ROM has not yet been run in mGBA or the native port
in this session. Native-vs-mGBA comparison, full 100% route, split-run
determinism, interrupted-job restoration and physical calculator tests
remain verification gates. Automatic continuation requires both TAS
workflow files to be present on the default master branch.

### 2026-12-02: on-demand ROM paging

The physical calculator passed the synthetic D1 pager probe (all eight
stages), all 3,000 memory-only inflations, and all 3,000 aligned random file
reads. It then reset while the old startup path was eagerly inflating and
pinning the common baseline; the last persisted progress marker was 193 of
280 pages. This puts the failure after the isolated tests and inside the
unnecessary baseline warm-up. It does not prove which specific baseline
page or operation triggered the reset.

The new runtime removes that eager baseline loop. A D1 fault now reads and
inflates only the page the CPU actually touched. Frames use a per-parity
CLOCK/second-chance replacement policy: accesses set a reference bit, and
the allocator clears referenced pages before reusing an unreferenced frame.
The UTLB invalidation-before-reuse path is unchanged. Baseline indices stay
in PCPK v1 for metadata and future prefetch planning, but are not pinned.

The host cache test now checks that a recently accessed page survives
same-parity cache pressure. CI builds a synthetic 16 MiB ROM/pak pair and
runs that cache test without needing the copyrighted game ROM.

This is bounded demand paging, not a claim that all page misses are invisible:
the first access to a cold page still performs synchronous storage I/O and
DEFLATE in the fault upcall. Smooth playback will be measured next; if cold
misses cause frame overruns, the next optimization is bounded prefetch using
room/boot manifests ahead of transitions, not restoring a full startup
inflate.

### 2026-12-02: aligned pak reader stress isolation

The first aligned-reader hardware log stopped during the memory-only inflate
phase, before the randomized file-read phase. The old boot logger used
`fopen/fwrite/fclose` at each progress checkpoint, so it still performed
storage I/O during that nominally memory-only test.

The current work:
- Buffers boot-log lines in add-in RAM and flushes with descriptor I/O only
  at explicit stage boundaries, not inside either stress loop.
- Runs 3,000 decompressions from one preloaded page, then separately runs
  3,000 randomized reads selected from valid pak slots (no skipped iterations).
- Records completion counts and a lightweight read checksum.
- Bounds PCPK metadata and page payload offsets against the actual file size.
  Interrupted seeks/reads retry at the same aligned offset; short payload
  reads fail rather than continuing from a potentially unaligned offset.
- Moves the cglink include directory dependency from BOOTLOG to
  `TMC_FXCG_D1_PAGER`, fixing the hardware build configuration.

The code changes are on
`wip/fxcg-pak-read-stress-isolation`. Physical-calculator validation is
still required; emulator and host tests do not validate the OS storage
implementation.

## Phase 1: what the game code needs from the port layer

Linking the PC build's `src/` objects alone leaves 1,357 undefined symbols,
all provided by `port/`. Grouped by what the calculator build does with them:

| Group | Files | Symbols | Calculator build |
|---|---|---|---|
| ROM data tables (generated) | `data_stubs_autogen.c`, `data_const_stubs.c`, `port_linked_stubs.c`, `stubs_autogen.c` | about 1,140 | compile, except `data_const_stubs.c`: its symbols point into the ROM window |
| ROM, memory and game helpers | `port_rom.c`, `port_gba_mem.c`, `port_gameplay_stubs.c`, `port_draw.c`, `port_animation.c`, `port_text_render.c`, `port_math.c`, `port_hdma.c`, offset/region/script/room tables, `port_stubs.c` | about 120 | compile; `port_rom.c` reads the ROM through the D1 window (`TMC_ROM_WINDOW`) |
| GBA BIOS | `port_bios.c`: `VBlankIntrWait`, `CpuSet`, `LZ77UnComp*`, `Div`, affine set-up, `SoftReset` | 12 | **done**: `VBlankIntrWait` in `port/fxcg/fxcg_main.c` on a gint timer; the rest compiles from `port_bios.c` |
| Saves | `port_save.c`: `EEPROM*` and save-profile calls | 9 | **compiles** from `port_save.c` (file in storage memory); later through the launcher |
| Sound engine entry points | `port_m4a_stubs.c`: `m4aSongNumStart`, `m4aSoundMain` and friends | 12 | **silent** for now (`fxcg_stubs.c`); the D2 hook to the ESP32 later |
| Assets | `port_asset_loader.cpp`: gfx and palette groups, map data | 6 | **stubbed**: every call site falls back to the ROM, so no asset paks are needed |
| Presentation and settings | `port_ppu.cpp`, `port_runtime_config.cpp` | 11 | **done**: the D3 scaler in `fxcg_main.c`; fixed settings in `fxcg_stubs.c` |
| PC-only features | randomizer, Reborn, TTS, level editor, debug actions, soft slots, `port_m4a_backend.cpp` | about 50 | **stubbed** in `fxcg_stubs.c` (randomizer and soft slots could return later) |

So the calculator platform layer is small: BIOS, saves, audio hooks, assets,
presentation and settings, plus stubs for the PC-only features.

### 2026-11-20: SH4AL-DSP memory-mapped TLB execution constraint

The Renesas [SH4AL-DSP Software Manual, Rev. 1.50](https://www.renesas.com/en/document/mas/sh4al-dsp-software-manual) resolves the execution-context question:

- §7.6 (printed page 235): software reads/writes the memory-mapped ITLB/UTLB only from a privileged program executing in P2. Access issued from another area is explicitly not guaranteed. After the access, execute `RTE` or `ICBI` before returning to an area outside P2; the `IRMCR.MT=0` shortcut is not the portable choice.
- §7.4.3 (printed pages 226–227): `LDTLB` must execute from P1 or P2, selects the destination entry through `MMUCR.URC`, and requires `RTE` or `ICBI` before accessing a TLB-translated area again.

Consequences for D1:

- The exception catcher runs in the normal add-in mapping (P0). It may classify the exception and select an already-resident frame, but it cannot directly access the memory-mapped UTLB arrays or execute `LDTLB` from that callback.
- A small assembly trampoline is required. Use P2 for memory-mapped UTLB array access, or P1/P2 for an `LDTLB` implementation. The trampoline must obey the post-access `ICBI`/`RTE` rule and avoid P0 stack/buffer accesses after the TLB operation until that transition has occurred.
- The existing `tlb_state_probe.c::snapshot()` reads UTLB arrays from ordinary C/P0 code. Its artifact is build-verified only and must not be run as the hardware snapshot until those reads are moved into a P2 trampoline.
- Gint's exact local `src/mmu/mmu.c` also reads UTLB arrays through ordinary C. `GINLINE` is `always_inline inline`, not a P2 placement annotation. Its object is LTO IR, so the empty `.text` section and unhelpful `objdump -dr` output do not reveal the final instruction address. Inspect the final Picori ELF and section map; reconcile this source path with the manual before relying on it.

No UTLB entries have been written, no replacement policy has been selected, and `Fxcg_RomInit()` remains fail-closed. Hardware snapshot and refill experiments remain outstanding.

### 2026-11-20: SH4AL-DSP UTLB access rule versus final ELF placement

The target-specific [Renesas SH4AL-DSP Software Manual, Rev. 1.50](https://www.renesas.com/en/document/mas/sh4al-dsp-software-manual)
is now the primary reference. It matches the SH4AL-DSP MMU family named in
Gint's `include/gint/mpu/mmu.h`:

- §7.6 (printed page 235): memory-mapped ITLB/UTLB arrays may be read or
  written only by a privileged program executing in P2; access from another
  area is not guaranteed. After the access, software must perform the
  prescribed transition before accessing/fetching outside P2.
- §7.4.3 (printed pages 226–227): `LDTLB` must execute from P1 or P2, selects
  an entry using `MMUCR.URC`, and requires a post-operation transition before
  returning to code using TLB-translated addresses.

The local Gint checkout is identified as version `2.11.0`, commit
`badbd0fd2bd8ac796fd55d49b93691741bd8a139` (`GINT_HASH 0xbadbd0f`). The final
Picori ELF, built with LTO, places `utlb_translate` at `0x003c457c` and
`mmu_uram` at `0x003c45f8`; both are in `.text` at `0x00300000` (P0), not in
P2. Gint's `mmu_uram()` calls `mmu_translate()`/`utlb_translate()` for the
SH4AL path, and `kinit()` uses `mmu_uram()` to determine the VBR location.

This exposes a specification/implementation discrepancy in the existing
Gint startup path. It is not by itself evidence of a hardware failure: the
manual says the behavior is not guaranteed, while the ELF establishes only
placement. Verify the actual call path on the OS 3.20.0202 calculator before
deciding whether Gint startup needs a P2 reader. The old LTO object was
insufficient for this audit; final linked ELF placement is now established.

The existing `TLB-STATE-PROBE.g3a` reads the P4 UTLB arrays from P0 C code and
must not be run on hardware. Replace that snapshot with a P2 routine. The
upper-DRAM P2 alias has only been data-tested; instruction fetch/execute from
that alias needs a separate probe. For D1, keep both installation options open:
direct UTLB array access in P2, or `LDTLB` from P1/P2. No entries have been
written, no `URB`/`URC` policy has been selected, and `Fxcg_RomInit()` remains
fail-closed.

### 2026-11-20: final-ELF instructions confirm P0 UTLB reads

The final linked `port/fxcg/build-cg/picori` ELF was disassembled around
`_utlb_translate` (`0x003c457c`) and `_mmu_uram` (`0x003c45f8`):

- `_utlb_translate` loads the UTLB array bases `0xf6000000` and `0xf7000000`.
- Its instructions at `0x003c458a` (`mov.l @r1,r1`) and `0x003c4596`
  (`mov.l @r2,r2`) directly read those P4 arrays while executing in the P0
  `.text` section. The code scans 64 entries with a `0x100`-byte stride.
- `_mmu_uram` calls `_utlb_translate(0x08100000, NULL)` and ORs the result
  with `0x80000000` to produce the P1 alias used by Gint's URAM/VBR setup.

This is instruction-level confirmation of the P0/P2 specification discrepancy,
not evidence of a runtime failure. The ELF establishes the call and placement;
it cannot establish whether the access succeeds on OS 3.20.0202 hardware. Since
Gint calls `mmu_uram()` during `kinit()`, a successful launch of this exact
Picori image to its application UI on the physical calculator would be useful
empirical evidence for this particular target configuration. Record the
`.g3a` SHA-256 and result. It would not change the architectural constraint for
a new TLB handler or make P0 access portable.

`TLB-STATE-PROBE.g3a` is still unsafe to run: its snapshot also performs P0
P4-array reads. A corrected snapshot must move those reads to P2 and pass a
separate P2 instruction-execution probe. No UTLB entries have been written,
no `URB`/`URC` policy has been selected, and `Fxcg_RomInit()` remains fail-closed.

## Log

### 2026-11-25: big-endian validation of the calculator configuration

`tests/fxcg50-bigendian` builds the calculator configuration of the game
(`TMC_EMBEDDED`, `TMC_ROM_WINDOW`, the fx-CG50 frontend with a host stand-in
for gint) twice: big-endian 32-bit PowerPC run under `qemu-ppc`, and
little-endian 32-bit x86. Only byte order differs, so a frame hash that
differs points at a byte-order bug in code the calculator runs.
`run_compare.sh` builds both, runs an input script and prints the first
differing frame; `HOST_DUMP_FRAME` dumps palettes, OAM, I/O and VRAM for
a frame.

- **Input scripts:** `input-title.txt` (3,000 frames: title, file select,
  name entry), `input-intro.txt` (12,000 frames: new file, save, file view,
  the intro) and `input-play.txt` (13,700 frames: the intro, Link waking,
  the stairs, the workshop and the talk with Zelda and the blacksmith)
  match on every frame (2026-12-01).
- **Opening scene fixed in every ROM-only build:** sprite animations came
  only from the asset tree, so with no asset tree (the calculator, or
  `TMC_ROM_ONLY`) no entity animated and scripts waiting on an animation
  never finished: Link stayed asleep. Found by bisecting the ROM-only
  fallbacks (`TMC_ROM_ONLY_ALLOW`).
- **Fixed so far:** the PPU was never bound to the GBA memories on the
  calculator (black screen); bit-fields get the GBA layout on big-endian
  (`scripts/fxcg/be_bitfields.py`, 47 runs; `Dialog` by hand); I/O, EWRAM
  and IWRAM hold host-order values; text tables, glyph words, sprite frame
  tables, script operands and several ROM pointer tables are read
  little-endian; tilemap entries keep GBA byte order (`TILE_LE16`);
  ROM records read in place (`RoomHeader`, `EntityData`, `TileEntity`,
  `Transition`) are declared with GCC's little-endian scalar storage order
  (`GBA_LE_STRUCT`); room map, tile-type and tile-index arrays are swapped
  to host order as they load, while `subTiles` (copied into tilemaps)
  keeps GBA order; window HDMA tables are built as host halfwords.
  Later: GBA type puns over byte data (`GBA_LE16_AT`/`GBA_LE32_AT`), sprite
  sub-entry offsets, collision shape rows, direction masks and slope bits,
  and every read of the 47 ROM-window symbols declared u16/u32/s16.
- **32-bit (not byte-order) bugs found on the way:** a native `Font` misread
  as a GBA blob, and room map data landing 4 bytes off; both are now
  fixed, so the 32-bit little-endian build renders Link's house like the
  PC build.
- **Calculator address clash:** the add-in's RAM and stack
  (`0x08100000-0x0817FFFF`) lie inside the GBA ROM range, so
  `port_resolve_addr` would have turned a stack buffer handed to
  `DmaCopy` into a ROM address. That range is now treated as native on
  `TMC_FXCG`. The host harness cannot reproduce this one (its program is
  linked at `0x40000000`).

### 2026-11-23: D1 pager passes in the emulator; CI runs it

- **Local smoke test:** the pinned `Heath123/casio-emu` was built here, and
  the existing Picori smoke test passed: `PICORI_CASIO_EMU_RESULT=PASS`.
- **Probe on the stock emulator:** `D1-PAGER-PROBE` stopped at the OS
  syscall dispatcher. The emulator has no OS and no MMU.
- **Test-only MMU extension:** added to the harness (`--d1-pager`,
  `mmu_window.c`). It is spliced into a copy of the emulator sources at
  configure time, so the pinned checkout and the existing tests are
  unchanged.
- **Probe result with the extension:** all eight stages PASS, with 6,184
  window misses, 3,093 syscall 0x09 mappings, 3,084 evictions and
  `REGS_MISMATCH_MASK=0000`.
- **Planted bugs:** with UTLB invalidation removed, the eviction stage
  fails. With r5 not restored in the upcall, stages 2-4 fail
  (`REGS_MISMATCH_MASK=0020`).
- **CI workflow:** `fxcg50-emulator.yml` now checks out `external/fxLauncher`
  and runs the probe in the emulator. It requires `RESULT=PASS`, all eight
  stages and a zero register mask, and uploads the report. It then builds
  the hardware variants (`D1-PAGER-PROBE.g3a`, and `Picori-D1.g3a` with the
  pager) and uploads them as `fxcg50-d1-pager-hardware`, without running
  them.

### 2026-11-23: D1 pager built; hardware results folded in

Hardware files received (OS 3.20.0202): `TLBSNAP`, `TLBSLOT`, `RAMCHECK`,
`PCPKLOG`, `OS-PAGING`, `D1-MAP-PROBE` (PASS), `COLD-DATA-TLB-MISS` (PASS),
and `D1TLBH.TXT`, which is 650 zero bytes: a run that died before writing.

Design decided by those results (details in `fx-cg50-d1-pager.md`):
- No `LDTLB` anywhere. UTLB 55-62 are the permanent add-in RAM mappings and
  `URB=63`, so a refill at `URC` could unmap the stack.
- **Resident window pages:** mapped from the TLB-miss handler with OS syscall
  `0x09` and flags `0x6C`, the call the mapper probe validated, in the OS's
  own slot pool.
- **Pages not yet resident:** fetched by an upcall in normal context, never
  inside the exception.
- **Eviction:** clears the UTLB entry from P2.
- **Add-in misses:** gint's stock `0x0C` path, unchanged.

Added:
- **Pager sources:** `port/fxcg/fxcg_tlbh.S` (replaces `.gint.tlbh`; 0x120
  bytes, linker-asserted at most 0x200), `fxcg_p2_tlb.S`, and the pager in
  `fxcg_rom.c`.
- **Probe:** `tests/fxcg50-d1-pager-probe/` for `D1-PAGER-PROBE.g3a`, eight
  stages, with the report saved after each one.
- **Host test:** `port/fxcg/tests/test_rom_cache.c`. It passed on the new pak:
  1,140 pages byte-identical, 3,416 evictions, pinned pages kept.
- **Inflate dependency:** `external/fxLauncher` submodule, for `cglink_inflate`.
- **Build options:** `TMC_FXCG_D1_PAGER` and `TMC_FXCG_D1_PAGER_PROBE`, both
  off by default. The default `Picori.g3a` still uses gint's handler
  (`_gint_tlbh_size` 0x70) and fails closed.

**The earlier pak would have failed on the calculator.**
- The calculator has no asset loader. The PC loaded texts, area tables and
  sprite pointers from extracted assets, so its sweeps never touched those
  ROM pages.
- `TMC_ROM_ONLY=1` in `port_asset_loader.cpp` makes the PC take the same ROM
  fallbacks. A boot run then touched 54 play pages instead of 15.
- The ROM-only sweep (`rom_touch_sweep.sh` now sets it) and the new boot
  capture (`rom_touch_boot.sh`, passed with `build_page_pak.py --boot=`)
  give:

| | Asset-backed pak (earlier) | ROM-only pak |
|---|---:|---:|
| Validated rooms | 590 | 590 |
| Unique pages | 582 | 1,140 (4.45 MiB raw) |
| Pak size | 0.89 MiB | 2.63 MiB |
| Pinned baseline | 128 | 165 (234 KiB compressed) |
| Per room beyond baseline | - | median 36 KiB, p90 66 KiB, max 132 KiB |

Room `0x8a:0x02` runs to completion with assets, but under `TMC_ROM_ONLY`
it hangs until the 300 s timeout (exit 137), after
`ResolveRomPtr: address 0x00880000 is outside ROM`. It is left out of this
pak. It may be a bug in the ROM fallback path the calculator uses, and is
not yet investigated.

**Still open, and probably the next blocker after paging:** byte order. The
game reads ROM structures in place (room headers, scripts, entity lists).
Only a few paths have `TMC_BE` swaps, so on the big-endian SH-4 other
multi-byte ROM fields may read wrong. No big-endian run of the game has been
done yet (plan Phase 0 item 2).

### 2026-11-20: exact Picori artifact for the Gint startup check

Candidate hardware-test image: `port/fxcg/Picori.g3a`. The local `sha256sum` output on 2026-11-20 reported SHA-256 `ee0b7692fc77e39f168aa026a77f9c82bd51c4e29c7dd3847a70197c2f086d0d`. This identifies the image to test; it is **not** a recorded hardware result.

Because `port/fxcg/fxcg_rom.c::Fxcg_RomInit()` intentionally returns `false`, the expected screen after successful Gint startup and entry into `Fxcg_GameMain()` is:

- `Picori: cannot open the ROM pages.`
- `ROM window (plan D1) not built yet.`

Reaching this diagnostic establishes that execution passed Gint startup and reached Picori's fail-closed ROM-initialization path. It does **not** mean ROM paging works or that the game booted. Record the observed result against this exact hash. A hang, reset, blank screen, or different message is a different result. **Do not run `TLB-STATE-PROBE.g3a`.**

### 2026-11-20: Picori startup diagnostic confirmed on hardware

On the fx-CG50 running OS 3.20.0202, the user confirmed that Picori rendered
its expected fail-closed diagnostic (`Picori: cannot open the ROM pages.` /
`ROM window (plan D1) not built yet.`). Pressing EXE dismissed the screen and
returned from the add-in. The earlier report that no key closed it was not
reproduced on the subsequent run.

This confirms Gint startup, entry into `Fxcg_GameMain()`, the intentional
`Fxcg_RomInit()` failure path, and the normal key-wait/return path. It does not
validate ROM paging or game startup. The candidate SHA-256 in the preceding
startup-artifact record was not re-read alongside this observation, so the
hardware result is recorded without claiming a newly verified hash binding.

### 2026-11-20: ordinary P2 execute/return hardware gate passed

On the fx-CG50 running OS 3.20.0202, the user ran the exact
`P2-EXEC-PROBE.g3a` artifact and confirmed `P2 execute + return: PASS` with
`0x00000035`. The artifact SHA-256 was
`10e0cc372bfd215e46467ee184ebf542e4f705c84ea2bd39321c67ff212adfb4`.
The result validates the tested six-byte P2 instruction fetch, `RTS` return,
and resume in P0 on this calculator. It does not validate the TLB-miss
exception vector or `SR.BL=1` execution. The next separate diagnostic is the
synthetic MD/RB/BL P2 probe; see `docs/fx-cg50-p2-bl-rb-probe.md`.

### 2026-11-20: D1 gate audit and CI state

The current `fx-cg50` HEAD is `c2357c913eb180abdcc37946c848d759ffdc916d`
(`fx-cg50: add read-only UTLB state probe`).

- The fx-CG50 emulator workflow run
  [44501057061](https://github.com/HelaFaye/tmc/actions/runs/44501057061)
  passed. It built and linked `Picori.g3a`, built the Gint TLB-hook link probe
  and checked its ELF, built/uploaded `TLB-STATE-PROBE.g3a`, and booted Picori
  in the headless emulator. The read-only probe artifact is
  [14517202532](https://github.com/HelaFaye/tmc/actions/runs/44501057061).
  This is a build/emulator result, not evidence that the UTLB snapshot has
  been read on hardware or that a custom handler can refill a ROM page.
- The general CI run
  [44501057235](https://github.com/HelaFaye/tmc/actions/runs/44501057235)
  passed the fx-CG50 memory-layout validator and host validation tests. Its
  Android arm64/x86_64 job failed after `libmain.so` compiled and linked:
  the subsequent `xmake build -y tmc_pc` process exited with SIGSEGV (139).
  This is an unresolved CI/tooling failure, not a reported SH-4 compile or
  emulator failure. A job retry was rejected by GitHub with HTTP 403, so it
  has not been rerun.
- CI's CMake configure log found Gint 2.11.0 (minimum 2.11). The
  `.gint.tlbh` link probe verifies that the application-provided `_gint_tlbh`
  is the first byte of a four-byte handler section, replacing the archive
  member at link time. The workflow pins the `casio-cg50` recipe commit, but
  its Dockerfile installs Gint through GiteaPC without pinning a source
  commit. In the recorded run, both GiteaPC install layers were Docker-cache
  hits, so the exact Gint source commit used by CI is not recorded. The
  `rte; nop` stub is nonfunctional and must never be executed.
- A public Gint source mirror whose CMake project declares version 2.11.0
  shows `kinit()` copying the `.gint.tlbh` bytes to `VBR + 0x400` before
  switching VBR. Its stock CG miss handler checks the fault address and
  services the normal add-in code window (`0x00300000` through
  `0x00300000 + _srom`) through syscall 12 at `0x80020070`; faults outside
  that range are forwarded to `VBR + 0x100`. This is a source-level
  cross-check, not proof that the mirror is the exact commit in the local
  or CI-installed archive. See the source links in the D1 spike document.
- The original `TLB-STATE-PROBE.g3a` was built to record MMUCR, PTEH, PTEL,
  VBR and all 64 UTLB address/data entries, but its current implementation
  reads the P4 arrays from P0. **Do not run this artifact on hardware.**
  First validate instruction execution from the upper-DRAM P2 alias; then
  move the snapshot reads into a P2 routine, rebuild, and only then capture
  all four display pages and the register summary on OS 3.20.0202.
- D1 remains blocked until the exact Gint 2.11.0 hook/exception behavior and
  the target UTLB allocation/replacement policy are understood. Next order:
  hardware snapshot; isolated two-resident-page mapping/boundary-read test;
  repeated refill and eviction; cache exhaustion and unmapped-page failure.
  The exception path may map only an already-resident frame: file I/O and
  DEFLATE stay outside TLB-miss context. PCPK/game integration follows only
  after those tests pass. `Fxcg_RomInit()` remains fail-closed.

### 2026-11-18: corrected post-intro ROM working-set sweep

The full corrected sweep attempted 592 area/room pairs from 74 named areas.
The harness validated 590 destinations after settling; two attempts were
rejected (`0x49/0x00` did not arm its warp, and `0x89/0x06` redirected to
`0x88/0x1a`). The 590 validated runs touched 506 unique play pages
(2,072,576 bytes; 1.98 MiB), with 15 minimum, 21 median and 79 maximum
pages per room (Hyrule Town `0x02/0x01`, 316 KiB). The clean load-phase
union remains 116 pages (464 KiB). The earlier 478-page / 0.74 MB pak
figures came from the prior sweep and are superseded. The page pak, common
baseline and compressed-size figures have not yet been rebuilt from this
corrected dataset; rerun the host packer before using those figures for
calculator storage or preload budgeting.

### 2026-11-18: upper DRAM validated on fx-CG50 OS 3.20.0202

`tools/fxcg50-ramcheck/RAMCheck.g3a` v2 ran on the target calculator and
passed the complete candidate region through the uncached P2 alias. The
saved report recorded:

| Measure | Result |
|---|---:|
| P1 range used by Picori `.xbss` | `0x8c4e0000..0x8c800000` |
| P2 alias used by RAMCheck | `0xac4e0000..0xac800000` |
| Physical range / capacity | `0x0c4e0000..0x0c800000` / 3,200 KiB |
| 4 KiB blocks | 800 / 800 |
| Checks passed | 12,001 |
| Failed checks | 0 |
| Restore failures | 0 |
| Result | **PASS** |

The probe tested byte, halfword and word patterns, within-block address
patterns, walking data bits and distinct cross-block page signatures. It
saved and verified the original contents. The linked `.xbss` is 1,539,760
bytes, ending at `0x8c657eb0`, leaving 1,737,040 bytes in the configured
region. This validates read/write access and restoration on this calculator
and OS version during the test session; it is not a guarantee about every
OS version or future lifecycle. The physical DRAM backing Picori's P1
linker region is hardware-tested on the target OS 3.20.0202 through P2.


### 2026-11-18: Picori.g3a links

`cd port/fxcg && fxsdk build-cg` builds `Picori.g3a` with fxSDK and gint:
the 619 game files, 31 files of the PC port's portable layer compiled
unchanged, and the new calculator platform in `port/fxcg/`.

| Section | Size | Where it goes |
|---|---|---|
| Code (`.text`) | 845 KB | add-in ROM mapping (2 MB limit) |
| Read-only data | 303 KB | add-in ROM mapping |
| So the add-in file | 1.15 MB | storage memory (later: the launcher loads it from SD, D7) |
| Game BSS | 1.54 MB | `sysram`, see below |
| gint's static RAM (491 KB) | almost all free | page cache and heap |

`port/fxcg/`:
- `fxcg_sys.c` is the gint side: keyboard (D-pad on the arrows, A = SHIFT,
  B = ALPHA, L = F1, R = F2, Select = F5, Start = F6 or EXE; MENU visits the
  main menu), a 60 Hz timer for VBlank, `dupdate`, and `main()`.
  `fxcg_main.c` is the game side: `VBlankIntrWait` (buttons into KEYINPUT,
  render, the D3 scaler 240x160 -> 336x224 into RGB565 VRAM, wait for the
  tick, `VBlankIntr`) and the start-up. They are split because gint's `u32`
  is `unsigned long` and the game's is `unsigned int`; no file includes
  both, and `fxcg_sys.h` uses only standard types.
- `fxcg_stubs.c` switches off the PC-only features with the values the PC
  port uses when they are off: asset loader (every call site falls back to
  the ROM), randomizer, Reborn, TTS, soft slots, level editor, bug reporter,
  window settings, analog stick, debug menu. Sound (the m4a backend) is
  silent until the ESP32 plays it (D2).
- `fxcg_libc.c`: `getenv` (no environment: every `TMC_*` switch is off) and
  `readlink`, the only C library functions fxlibc lacks.
- `fxcg_rom.c` is a placeholder: the add-in shows "ROM window (plan D1) not
  built yet" and waits for a key. The D1 window is the next step.
- `fxcg.ld`, `rom_symbols.ld`, `CMakeLists.txt`, `sources.cmake` (from
  `scripts/fxcg/gen_sources.sh`), and two plain icons.

Shared files, all guarded so the PC build is unchanged (three objects
byte-identical, `port_bios.o` the same functions in a different order):
- `port_bios.c`: its SDL frontend half is under `#ifndef TMC_EMBEDDED`; the
  BIOS half (`CpuSet`, `LZ77UnComp*`, `Div`, `Sqrt`, affine set-up,
  `SoftReset`, `RegisterRamReset`) compiles for the calculator as it is.
- `port_save.c`: no `fsync` on embedded targets. On big-endian targets the
  save-image checks read the game's structs natively, as `src/save.c` does,
  so calculator saves are big-endian and not interchangeable with PC saves.
- `include/port_target.h`: `TMC_FXCG` also implies `TMC_ROM_WINDOW`: the
  ROM sits at a fixed address and the linker places ROM-resident symbols in
  it. `port_rom.c` and `port_linked_stubs.c` then neither copy `gMapData`
  into RAM nor fall back to compiled-in ROM tables.

**ROM tables stay out of the add-in.** The PC build compiles
`port/data_const_stubs.c`, 400 tables copied from the ROM (0.99 MB). The
calculator build leaves it out; `scripts/fxcg/gen_rom_symbols.py` writes
`rom_symbols.ld`, which defines each of those symbols, and `gMapData`, at
`FXCG_ROM_WINDOW` (0x20000000) plus its ROM offset. The tables are read
through the same paged window as the rest of the ROM, the add-in shrinks by
1 MB, and it contains no ROM data: only names and offsets. The two remaining
compiled-in fallbacks (`kFrameObjListsData`, `kExtraFrameOffsetsData`) are
unreferenced on the calculator and dropped by the linker.

**sysram placement corrected from the hardware memory map.** The game's own BSS
(GBA EWRAM 256 KB, VRAM 96 KB, `gFrameObjLists` 200 KB, PPU frame/line
snapshots and map buffers) is about 1.54 MB. The old `0x8c200000` placement
is unsafe on newer OS versions: that DRAM area is cleared/used by the OS.
`fxcg.ld` now places the BSS at `0x8c4e0000`, the P1 alias of physical
`0x0c4e0000`, in the upper 3,200 KiB that the fx-CG50 memory investigation
found untouched by the OS. The linker asserts that `.xbss` fits. RAMCheck v2 passed the complete
3,200 KiB range through the uncached P2 alias on the target fx-CG50 running
OS 3.20.0202: 800/800 4 KiB blocks, 12,001 checks, zero failed checks and
zero restore failures. The linked `.xbss` ends at `0x8c657eb0`, leaving
1,737,040 bytes in the configured region. This validates read/write access
and restoration on this calculator and OS during the test session; it does
not guarantee the same behavior on other OS versions or future lifecycles.
`fxcg_main.c` clears this region at startup.

Open risks found while linking:
- **Byte order of ROM structures read in place.** Code that reads ROM data
  through typed pointers (for example `gFrameObjLists[i]` as a `u32` in
  `port_draw.c`) gets little-endian values on a big-endian CPU unless a
  `TMC_BE` swap exists on that path. Phase 0 item 2 (a big-endian build
  under qemu, frame hashes against the PC) finds these.
- **Frame time.** VirtuaPPU renders 32-bit pixels that are then converted
  to RGB565; rendering straight to RGB565 is the first optimisation once the
  game runs.

Next: the D1 window in `fxcg_rom.c`: a TLB-miss handler chained in front of
gint's, a page cache in gint's static RAM, and pages read from the page pak
in storage memory.

### 2026-11-18: the whole game code compiles for the fx-CG50

`scripts/fxcg/sh_compile_check.sh` compiles every file of the game build
(the PC build's own `src/` list, 619 files, plus the 4 generated data-stub
files) with `sh-elf-gcc -m4-nofpu -mb -Os -DTMC_FXCG`: **623 of 623 compile**.

| | Size (per-file objects, not linked) |
|---|---|
| Code and read-only data | 2.03 MB |
| of which `data_const_stubs.c` (constant ROM tables) | 0.99 MB |
| So game code and its own read-only data | about 1.0 MB |
| Zero-initialised RAM (bss) | 1.63 MB, mostly `gMapData` (1 MB) and `gFrameObjLists` (200 KB) |

What changed to get there:
- `PORT_PTR64` in `include/global.h`: 88 padding blocks across 83 files that
  added 4 or 8 bytes under `PC_PORT` to make room for 64-bit pointers now
  depend on pointer size. On 32-bit targets the structs keep the GBA layout,
  and the existing layout asserts check exactly that.
- `include/port_target.h`: `TMC_FXCG` implies `TMC_EMBEDDED` (no SDL,
  threads or OpenMP; 32-bit types) and `TMC_BE` (big-endian data swaps). The
  `TMC_N64` guards were split between them; the N64 boot markers in
  `src/main.c` stay N64-only. `fade.c`'s halfword reads go under `TMC_BE`,
  since they also fix byte order.
- `port/port_ppu.h` no longer needs SDL on embedded targets.

The 64-bit PC build is unchanged: all 736 of its object files compile to
identical code before and after (disassembly compared), and Hyrule Town
touches the same 80 ROM pages during play.

Correction: the load-phase figure from the room sweep (2277 pages, 8.9 MB)
came from the `rom_data/` page cache the sweep's run directories reused. A
clean run touches 116 pages (464 KB) while loading.

Next: link. The undefined symbols are the port layer `port/fxcg/` provides
(BIOS, saves, m4a hooks, assets, presentation, settings) plus stubs for the
PC-only features; see "Phase 1: what the game code needs" above.

### 2026-11-17: first SH-4 compile of the game code

`sh-elf-gcc -m4-nofpu -mb -Os` over `src/` and the generated data stubs,
with the PC defines plus `TMC_N64` (its 32-bit big-endian guards): 537 of 625
files compile. Per-file objects, not linked, so sizes are upper bounds.

| | Size |
|---|---|
| Code and read-only data, all compiled files | 1.81 MB |
| of which `data_const_stubs.c` (constant ROM tables) | 0.99 MB |
| So game code and its own read-only data | about 0.8 MB (from 86% of the files) |
| Zero-initialised RAM (bss) | 1.62 MB, almost all in `port_linked_stubs.c`: `gMapData` 1 MB, `gFrameObjLists` 200 KB, `gCollisionMtx` 70 KB, `gMapTop` 48 KB |

What this means:
- Game code fits comfortably in RAM next to a page cache (D7).
- The constant ROM tables (about 1 MB) are data, not code: they can come
  from the page pak instead of the executable.
- `gMapData` and `gFrameObjLists` are copies the PC port makes of ROM data;
  on the calculator they should read through the page cache instead of
  occupying 1.2 MB of fixed RAM.

The 88 failures are Phase 1's first list:
- generated headers the PC build creates (`assets/gfx_offsets.h`,
  `assets/map_offsets.h`), to generate for the calculator build too;
- static assertions on entity layouts that encode the PC's 64-bit pointer
  padding ("Enemy::child +4 pad"); they need a 32-bit variant;
- the rest are to be triaged.

### 2026-11-17: repositories split, toolchain working

- The graphics and launcher work is now split into repositories:
  HelaFaye/fxOGL (renamed from CasioMini3D), fxGLMark, fxglxgears, fxSDL and
  fxLauncher (launcher, `lib/cglink` link library, ESP32 firmware). The
  Picori port stays here.
- The SH-4 toolchain is verified: fxGLMark builds for the fx-CG50 (536 KB
  `.g3a`). That surfaced two fxOGL bugs, now fixed: fxGLMark's add-in was
  missing a source file and did not link, and fxOGL's CMake leaked the
  calculator's C headers into host builds on machines with fxSDK installed.
- libprof's GiteaPC recipe also builds for the ClassPad (`fxCP`), which gint
  was not built for; install it with `fxsdk build-cg install` from its
  GiteaPC directory instead.

### 2026-11-17: toolchain, final working-set numbers

- The SH-4 toolchain (fxSDK, `sh-elf-gcc` 14.1.0, binutils 2.42, OpenLibm,
  fxlibc, gint, libprof) is built from the GiteaPC recipes. The development environment
  needed `gitea.planet-casio.com`, `git.planet-casio.com` and `ftp.gnu.org`
  allowed. The recipes download from `ftpmirror.gnu.org`, which redirects to
  arbitrary mirrors, so the archives are fetched from `ftp.gnu.org` first and
  placed where the recipes look for them.
- Room sweep finished: 592 rooms. The game reads 478 ROM pages (1.87 MB)
  across them; the page pak is 0.74 MB. Details in the plan's Phase 0
  results.
- Decided: get the game running on the calculator (Phase 1) before any more
  ESP32 loading work.

### 2026-11-17: launcher architecture, preload simulation

- Decided: one launcher add-in owns the ESP32 link and runs everything loaded
  from the SD card (plan D7); internal storage holds only the launcher.
- `scripts/fxcg/build_page_pak.py` builds the page pak: each touched page
  deflated on its own, a resident baseline, a manifest per room. Compressors
  compared on per-room chunks: LZMA 32%, zstd 37%, deflate 39%, LZ4 51%.
  Deflate chosen for its small, fast decoder.
- `lib/cglink` (now in HelaFaye/fxLauncher): framing, pak reader, deflate decoder, page cache
  and page streaming, host-tested; `cglink_sim` showed that prefetching the
  next room leaves only the launch preload as a stall, even at 115,200 baud.

### 2026-11-17: ROM working-set measurement

- `port/port_rom_touch.c` (`TMC_ROM_TOUCH_LOG`): protects the ROM buffer and
  records the first access to each 4 KB page, for loading and for play. It
  sees the direct pointer arithmetic into `gRomData` too.
- `scripts/fxcg/rom_touch_sweep.sh` and `rom_touch_report.py`: boot a fresh
  game per room headless through the `TMC_ROOMCAP` harness and summarise.
- Building the PC port headless here needed xmake 3.1 built from source (the
  Ubuntu package is too old for the package repository), SDL 3.4.12 built
  from source as a console-only library (`SDL_UNIX_CONSOLE_BUILD`), and
  `XMAKE_USE_SYSTEM_SDL3=1`.

### 2026-11-16: plan

- The `fx-cg50` branch started identical to `master`.
- Module: ESP32-S3FH4R2 (4 MB flash, 2 MB PSRAM); no level shifter, so the
  calculator's TX level must be measured before wiring.
- A USA ROM matching `tmc.sha1` is available to the development session and
  kept out of every repository.

### 2026-11-20: synthetic BL/RB probe stalled; simplified follow-up

The staged `P2-BL-RB-PROBE.g3a` reached its final `8/8: Executing P2 wrapper` screen but did not return. The calculator was recovered with RESTART. The result is failed/inconclusive; the original nested-call test must not be run again. A replacement removes the nested P2 call/return and performs only register operations during the synthetic `SR.RB|SR.BL` interval. It remains unapproved for hardware until the new linked assembly is reviewed.

### 2026-11-20: preserve banked R0 in synthetic BL/RB probe

A review of the straight-line template found that `mov #53,r0` executed with
`SR.RB=1`, so it modified `R0_BANK1`. Although the normal C register bank was
restored before returning, the alternate bank was not preserved. The corrected
template writes the test value to unbanked `R9` instead; the second instruction
slot is a `nop`, preserving the 60-byte copy size. No banked GPR is modified
while `RB=1`. The protected interval still has no memory loads/stores, calls,
branches, stack operations, or literal loads. Instruction fetches from the copied P2 template necessarily continue; they are not data-memory loads or stores. The C progress
text now says “No data-memory loads/stores while BL=1” to distinguish data-memory
accesses from register/control-register operations and instruction fetches.

This is a preservation correction, not an explanation for the earlier stage-8
stall. The prior straight-line artifact is superseded and must not be run.
Rebuild and review the new linked template before any further hardware test.

## BL=1 data-memory wording clarification

The synthetic P2 BL/RB probe has **no data-memory loads or stores while
`SR.BL=1`**. The protected interval also contains no stack accesses,
literal-pool loads, calls, branches, or returns. Instruction fetches from the
copied P2 template necessarily continue; they are not data-memory loads or
stores. `STC SR,Rn` and `LDC Rn,SR` are CPU-register/status-register transfers,
not data-memory accesses. The exact guarantee is that no data-memory loads or stores occur during the protected BL=1 interval. Instruction fetches from the copied P2 template necessarily continue; they are not data-memory accesses.

### 2026-11-20: combined synthetic RB/BL hardware probe required restart

The latest straight-line `P2-BL-RB-PROBE.g3a` reached its final stage-8 screen
and required a physical calculator restart; it did not return to the result
screen. Inspection of the linked template exposed a concrete bug: the code
modified R8 with the test mask, then loaded that same modified R8 into SR at
the purported restore point. The wrapper never restored the original SR and
left RB/BL asserted through its epilogue and return. The run is therefore
invalid as a test of the protected interval. A distinctly named
`P2-FLAG-ISOLATION-PROBE.g3a` now separates RB-only from BL-only and preserves
the original SR in R8 while constructing the temporary SR in R10. The new
binary must be built and disassembled before any hardware run. Do not rerun the
old combined probe; D1 remains fail-closed.


### 2026-12-02: scoped TAS fixtures, access-counter correction and resume supervisor

The D1 startup decision remains demand paging: fetch/decompress the requested
page only when needed, use parity-correct cache frames and CLOCK replacement,
and leave the common baseline as an optimization hint rather than a mandatory
eager preload. Real-calculator lazy startup/gameplay validation is still
outstanding.

The Japanese-ROM measurement objective has two parts:
- replay a deterministic TAS in mGBA to gather logical page and exact-address
  ROM-read counts;
- replay the same normalized input in the native TMC port test build to
  validate the port and compare functional/game-state checkpoints.

The mGBA reference alone does not execute the TMC port. Its counters are
cumulative, saturating cartridge data-read start counts. Each read updates
its logical 4 KiB page count and exact start-address count; ARM/Thumb
instruction fetches are excluded. The shared LOAD_CART macro is instrumented
once and covers both GBALoad32 and each word loaded through GBALoadMultiple.
DMA source reads routed through the normal load16/load32 handlers are also
covered. The runner disables idle-loop speculative ROM lookahead so
speculative reads do not pollute the reference profile.

The supplied TASVideos files are registered as opening-segment smoke inputs,
not a full 100% route:
- improved file 637852173689250849: 18,653 frames;
- earlier file 637849923224841720: 19,043 frames.

The parser retains a strict separate full-run manifest contract. The Actions
workflow supports either a verified private full-run BK2 or one of the two
published opening clips. A separate workflow_run supervisor authenticates
the current checkpoint, falls back to the parent artifact when necessary,
and dispatches the successor run on a fresh runner. Graceful SIGINT/SIGTERM
checkpoints save the exact next input frame. A forced host loss before
artifact upload can only recover from the last successfully published
checkpoint.

**Verified in CI:** the pinned mGBA instrumentation patch applies, the
instrumented core and runner compile, BK2 parser/qualification tests pass,
encrypted-checkpoint round-trip and tamper rejection pass, continuation-planner
tests pass, and the runtime statistics self-test passes. The self-test includes
the direct GBALoadMultiple counter check described above.

**Still outstanding:** executing a real opening BK2 against the private
Japanese ROM, full 100% TAS collection, uninterrupted-versus-resumed final
state/counter equality, real interrupted-workflow continuation, native TMC
port replay comparison and physical fx-CG50 lazy-pager validation. The earlier big-endian workflow failure was superseded: current-head run 46890987857 completed successfully for host compile/link. Private-ROM frame comparison remains skipped.
Automatic continuation also requires both workflow definitions on default
branch master.
