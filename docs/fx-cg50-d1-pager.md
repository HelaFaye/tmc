# fx-CG50 D1 pager: the ROM window

Status: **implemented, host-tested, and passing in the emulator's test-only
MMU extension (`fx-cg50-emulator.md`, run in CI); not yet run on hardware.** The
default build stays fail-closed. The pager is built only with
`-DTMC_FXCG_D1_PAGER=ON`; its hardware test add-in only with
`-DTMC_FXCG_D1_PAGER_PROBE=ON`.

## What the hardware results decided

| Result (OS 3.20.0202) | Consequence for the design |
|---|---|
| `TLBSNAP`/`TLBSLOT`: UTLB 0-54 hold 4 KiB add-in pages; 55-62 are permanent 64 KiB add-in RAM mappings (`0x08100000`-`0x0817FFFF`); 63 maps VA 0. `URB=63` | A raw `LDTLB` at `MMUCR.URC` can land on 55-63 and unmap the stack. The pager never executes `LDTLB`. |
| `D1-MAP-PROBE`: PASS. Syscall `0x09` (r4 VA, r5 physical, r6 `0x6C`) mapped 8 window pages at `0x20000000` into OS slots 9-16; CRCs matched | Window pages are mapped with the OS's own mapper, in the OS's own round-robin pool. |
| `COLD-DATA-TLB-MISS`: PASS. A data read of a cold add-in page went through gint's stock handler (syscall `0x0C`) and returned the right word | The stock path is kept, instruction for instruction, for add-in misses. |
| `RAMCHECK`: PASS over `0x8c4e0000-0x8c800000` | Frames, the page table and the save area live in sysram (P1). |
| `PCPKLOG`: PASS. A PCPK v1 pak read and every page decoded from storage memory | The original PCPKLOG probe used stdio; the current D1 reader uses aligned, unbuffered `open/lseek/read` operations. |
| `D1TLBH.TXT`: 650 zero bytes | A run that died before its report was written. Every probe stage below saves its report before the next starts. |

## How it works

`gRomData = 0x20000000`, a 16 MiB window with nothing mapped.

`port/fxcg/fxcg_tlbh.S` replaces gint's `.gint.tlbh`. gint's `kinit()` copies
it to `VBR+0x400`, so it runs from P1; `fxcg.ld` asserts that it fits in the
`0x200` bytes before the interrupt entry at `VBR+0x600` (it is `0x120`). On a
TLB miss:

1. **Add-in code/data** (`0x00300000` to `0x00300000 + _srom`): gint 2.11.0's
   path, syscall `0x0C`.
2. **Window page whose frame is resident** (`fxcg_rom_phys[page] != 0`):
   syscall `0x09` maps the page to its frame with flags `0x6C`, as the mapper
   probe did, then `RTE`.
3. **Window page not resident:** no file I/O in exception context. The handler
   stores SPC, SSR and the page in `fxcg_rom_save` (P1) and returns into the
   upcall stub, part of the same copied section, with `IMASK = 15` and
   `BL = 0`. The stub saves r0-r7, PR, MACH and MACL, restores the game's SR,
   and calls `Fxcg_RomServiceFault()` in normal context. That reads the page
   from `/Picori.pak`, inflates it into a frame and records the frame. The
   stub then masks interrupts, restores every register, loads SPC and SSR,
   and `RTE`s to the faulting instruction. That instruction misses again and
   takes path 2. Between masking and `RTE`, the stub touches only P1 (its own
   code and `fxcg_rom_save`), so nothing can fault.
4. **Anything else:** gint's panic path (`VBR+0x100`).

`port/fxcg/fxcg_rom.c` keeps the page cache:

- 352 frames (1.38 MiB). The game's sysram use with them is 3.01 MiB of the
  3.2 MiB RAMCheck tested.
- Frames are split by page parity. The SH-4A operand cache is virtually
  indexed, and a frame is written through P1 but read through the window, so
  both aliases need the same index bit 12.
- PCPK's baseline table is retained as metadata for future prefetch planning;
  it is **not** inflated at startup. A page is read and inflated only on its
  first actual CPU access, then cached in one of the 352 frames.
- Replacement uses a per-parity CLOCK/second-chance scan. Recently accessed
  pages get another turn; cold pages are discarded. Explicitly pinned pages
  remain available for probes and future bounded prefetch use, but normal
  faults do not pin pages.
- Evicting a frame first drops its old window page from the UTLB.
  `fxcg_p2_tlb.S` is copied to a P2 buffer and run there (SH4AL-DSP
  manual 7.6). It clears V in the address-array entry with that VPN, then
  runs `SYNCO` and `ICBI` before returning. This is a write version of the P2
  snapshot routine that ran on hardware.

## Hardware test order

1. **`D1-PAGER-PROBE.g3a`** (`-DTMC_FXCG_D1_PAGER_PROBE=ON`). The same
   handler, P2 helper and cache code, with generated pages (word at offset
   `o` of page `p` = `(p << 16) ^ o ^ 0x5A000000`) and 8 frames. It writes
   `/D1-PAGER.TXT` after every stage:

   | Stage | Tests |
   |---|---|
   | `TLBH_INSTALLED` | `VBR+0x400` holds this handler |
   | `1_RESIDENT_MAP` | Path 2: syscall `0x09` from the miss handler |
   | `2_UPCALL` | Path 3: upcall, fetch, retry |
   | `3_REGISTERS` | r0-r7, r14, r15, MACH, MACL, GBR and T unchanged across an upcall (`REGS_MISMATCH_MASK=0000`) |
   | `4_BOUNDARY` | Last word of one page, first of the next |
   | `5_EVICTION` | 64 pages through 8 frames, forward and back: a stale UTLB entry would return another page's words |
   | `6_INTERLEAVE` | Window misses between add-in data misses (stock path) over 48 add-in pages |
   | `7_STRESS` | 3,000 pseudo-random reads over 256 pages |
   | `8_PINNED` | The pinned page survived |

   On a crash, the last `STAGE` line in the file is the last one that
   completed.
2. **`Picori.g3a` built with `-DTMC_FXCG_D1_PAGER=ON`**, only after the probe
   passes, with `/Picori.pak` in storage memory (see
   `fx-cg50-data-prep.md`). A ROM page missing from the pak stops the game
   with `ROM page N (0x...) is not in Picori.pak.`

## Known limits

- Window pages are mapped writable (flags `0x6C`, as validated). A game write
  to ROM, which a GBA ignores, would change the cached copy of that page.
- The fault service reads storage memory through gint's world switch from
  whatever point the game was at when it missed. The original `PCPKLOG`
  probe used stdio; the current D1 reader uses aligned, unbuffered descriptor
  reads in normal context. Physical-calculator validation of this new path
  remains required.
- CI runs the probe on an emulator MMU extension written for this test
  (`fx-cg50-emulator.md`). That checks the logic but not the SH7305's
  caches, ITLB or OS mapper, so the hardware run is still required.


## Latest verification and physical gate (2026-12-02)

Current-head emulator and hardware-build workflow:
[run 46890987802](https://github.com/HelaFaye/tmc/actions/runs/46890987802).
The synthetic D1 probe and PCPK-backed D1 probe both passed all eight stages;
the missing-pak run failed initialization as expected. The PCPK run recorded
3,607 filesystem reads / 6,391,180 bytes, 3,092 page fetches, 3,084 evictions
and invalidations, 3,091 upcalls, and zero register mismatches. These are
test-emulator measurements, not fx-CG50 filesystem measurements.

Fresh physical-test artifact:
[`fxcg50-d1-pager-hardware`, artifact 15610165432](https://github.com/HelaFaye/tmc/actions/runs/46890987802/artifacts/15610165432).
The downloaded `SHA256SUMS` was checked independently:

- `D1-PAGER-PROBE.g3a`: `fca377c5c3a4a297181f8adea01b747539db35cef0e8bae88baf8f957d2fb603`
- `Picori-D1-LAZY.g3a`: `8be13800807d89d2f01642cd441f6afaef03f89cbee601cf78cf664ce2913891`

Physical order remains mandatory: run `D1-PAGER-PROBE.g3a` first and retrieve
`/D1-PAGER.TXT`; only after all eight stages pass with
`REGS_MISMATCH_MASK=0000`, run `Picori-D1-LAZY.g3a` with the same
`/Picori.pak`. Retrieve `/PICORI.LOG` and verify the deferred-baseline
message, `Port_LoadRom done`, entry to the title/file-select path, room
transitions, doors/warps, repeated visits and a longer uninterrupted session.
The new lazy gameplay binary has been built and checksum-verified, but has not
yet been run on the physical calculator.

The emulator still reports `Invalid memory read at fffff004` after
`RESULT=PASS` and before `D1_EMU_DONE_CODE`. In the latest run it appeared at
PC `003003f8` in the synthetic test and `003003fa` in PCPK and missing-pak
tests. It remains an unresolved test-harness diagnostic; do not infer that
emulator PASS makes it harmless or that it represents a calculator hardware
fault.
