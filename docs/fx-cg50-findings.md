# fx-CG50 port: findings and audit

Running record of what we learned, for the port and for improving fx-CG50
emulation. Update with every finding.

## Hardware facts (OS 3.20.0202)

- UTLB 0-54: OS round-robin 4 KiB add-in pages; 55-62 permanent 64 KiB
  mappings of add-in RAM 0x08100000-0x0817FFFF; 63 maps VA 0; URB = 63.
- Syscall 0x09 (r4 VA, r5 PA, r6 0x6C) maps a 4 KiB page into slots 0-54.
- Syscall 0x0C serves add-in page misses (gint's stock TLB path).
- sysram 0x8c4e0000-0x8c800000 passes RAMCheck; 0x8c200000 hard-crashes.
- Memory-mapped UTLB array access must run from P2, then SYNCO + ICBI.
- **File I/O must run under `gint_world_switch()`.** gint 2.11 forwards
  open/read/lseek/fopen/fwrite straight to the BFile syscalls from the gint
  world, but `<gint/bfile.h>` says BFile cannot be used from within gint.
  Doing it anyway resets the calculator at random, with no error screen:
  Picori reset during pinning after 65, 105-113 and 193-225 pages on
  different runs, with or without the boot log. Reset breadcrumbs (below)
  placed two resets inside a boot-log write, one before the pak was even
  open. Aligned unbuffered reads only lowered the rate. The small probes
  that "passed" (SYSRAM-IO, D1-PAK-PROBE) were lucky, not safe. Fix:
  `port/fxcg/fxcg_os.c` (`Fxcg_OsCall`), used for every storage access.
- gint's stack on the fx-CG50 is 16 KiB, and BFile needs well over 12 KiB
  of it. Called from deep in the game (the save loader has an 8 KiB local),
  a BFile call overflowed it: gint panic 0x1080 "Stack overflow during
  world switch". `Fxcg_OsCall` now runs every OS call on its own 48 KiB
  stack in add-in RAM.
- OS file writes (appends, 8 KiB rewrites, a 256 KiB write, removes)
  inside `gint_world_switch()` leave 0x8c4e0000-0x8c7fffff untouched
  (SYSRAM-IO probe FORMAT=2, 2026-12-08).
- `rename()` (BFile_Rename) fails when the target exists: replace a file
  by removing it first. fxlibc's printf misreads `%.*s`.
- Upper DRAM survives these resets: breadcrumbs written through P2 at
  0xac7f0000 were intact on the next start (`fxcg_crumbs.h`). Before the
  first run that location held 0x01010101, so something other than Picori
  writes there at times (not seen during reads by SYSRAM-IO).

## What emulators need to model (casio-emu gaps found)

- No MMU/UTLB: add-in code at 0x00300000 and any VA window need TLB-miss
  exceptions, TEA/PTEH, the memory-mapped UTLB arrays (0xF6000000) and
  LDTLB. Our test-only extension (`tests/fxcg50-emulator/.../mmu_window.c`)
  covers only the D1 window.
- No OS syscalls: 0x09 and 0x0C (dispatcher 0x80020070) are needed for
  any add-in that pages; the extension fakes them.
- Permanent UTLB 55-62 and URB = 63 should be reproduced, so a raw LDTLB
  that clobbers the add-in RAM mapping fails like on hardware.
- Virtually indexed operand cache (index bit 12 aliasing) is not modelled;
  parity bugs in frame placement would pass in emulation.
- sysram ranges the OS uses are not modelled: writes to 0x8c200000 work in
  emulation but crash hardware.
- casio-emu computes an interrupt's vector (VBR + 0x600) when the event is
  raised, not when it is delivered. An interrupt held across
  `gint_world_switch()` then entered gint's handler blocks with the OS VBR
  installed and crashed. The extension recomputes the vector at delivery.
- No OS interrupt handlers: interrupts that arrive while the OS VBR
  (0x80020f00) is installed are dropped and counted
  (`os_world_irqs_dropped`); the real OS would service them.
- The extension's fake syscalls use no guest stack, so OS stack use (the
  0x1080 overflow above) cannot show up in emulation.
- No OS file system: the extension's `--fs DIR` serves the BFile syscalls
  gint uses, reads and Fugue-style writes (Create, Remove, Rename, Write),
  confined to DIR, so the pager's pak reads, the boot log and save files
  run in the emulator. Real storage timing, flash wear and fragmented files
  are not modelled.

## Port pitfalls found (big-endian / 32-bit)

- Add-in RAM and stack (0x0810xxxx) overlap the GBA ROM range; any
  "is this a GBA address" test must exclude it on TMC_FXCG.
- 64-bit assumptions: MapLayer +4 offset, Font GBA-blob heuristic.
- ROM bytes read natively: text tables, glyphs, scripts, sprite frames,
  room records, pointer tables. Fix with Port_ReadU16/32 or GBA_LE_STRUCT.
- Tilemaps stay GBA byte order (TILE_LE16); map/tile-type arrays and
  palettes are host order (swapped at load).
- Byte-built HDMA tables and u32-stored/s16-read buffers change meaning.
- Double swaps: LoadPalettes on data already in gPaletteBuffer.
- be_bitfields.py skips enum-typed bit-fields (Dialog fixed by hand).
- ROM-window symbols declared with multi-byte types (47 of 401) are read
  natively by game code; on big-endian every such read needs GBA_LE16_AT
  or GBA_LE32_AT. Check new uses against port/fxcg/rom_symbols.ld.
- Byte tables copied from the ROM into `u8[]` and cast to `u16*`
  (collision direction masks, slope bits, shape rows) have the same
  problem.
- Pointers are negative as `intptr_t` on the calculator (RAM at
  0x8c000000). The entity code's deleted test `(intptr_t)prev < 0` took
  every live entity for a deleted one; any sign test of a pointer is wrong
  there.
- 32-bit: room.c mirrored entity fields to 64-bit-only offsets, writing
  past the end of a 32-bit entity.
- ROM-only builds (calculator, TMC_ROM_ONLY) had no sprite animations:
  check every asset-loader entry point for a ROM fallback.
- The house exit stays shut until Link has talked to Zelda and the
  blacksmith (game behaviour, not a bug).

## Pak coverage

- PC ROM-touch sweeps miss pages the calculator build reads (65 of 278 on
  the intro script). Capture touches with the harness (`HOST_TOUCH`) and
  check a pak with `HOST_PAK` before copying it to the calculator.

## Audit of our 38 commits (2026-11-25)

- CI: PC builds (Linux x86_64/arm64, Windows x86_64/arm64, Android) and the
  fx-CG50 emulator job pass. macOS x86_64 fails because xmake segfaults
  (exit -11) before compiling: runner issue, not our code.
- CI has no ROM (ASSETS_TOKEN / vars.ASSETS_REPO unset on this fork), so
  ROM-based checks (PPU parity, BE harness) do not run there.
- Pager runtime (fxcg_rom.c, fxcg_tlbh.S, fxcg_p2_tlb.S): no bugs found.
  Frame parity matches window parity; all handler data is in P1 sysram;
  no interrupt path touches the window.
- Risk: gint_osmenu() lets the user run other apps; nothing guarantees
  they leave sysram (game BSS, ROM frames) intact.
- Risk: window pages are mapped writable; a stray ROM write sticks.
- Bit-field reversal is used only for host-order hardware structs (BgCnt,
  PlttData, OamData, SIO); ROM structs use the storage-order wrapper.
  Reversed blocks in definitions.h are in the non-PC_PORT branch (unused).
- port_resolve_addr exclusion: no GBA ROM literals in 0x0810-0x0817xxxx.
- Open: BE intro frames 8609-8671 differ (VRAM tilemap byte order).
- Remaining audit scope: tools, probes, CI workflow details.
