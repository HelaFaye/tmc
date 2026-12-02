# Japanese Minish Cap ROM-access statistics

This tooling runs a deterministic BK2 input stream in a pinned, instrumented
mGBA GBA core. It has two goals: provide an original-ROM reference workload
for functional testing, and collect actual ROM page/address read frequencies
for later demand-paging, read-ahead, retention and storage-layout decisions.

The statistics schema v2 contains cumulative counters, not an event trace:
- one saturating 32-bit count per 4 KiB ROM page;
- one saturating 32-bit count per exact cartridge data-read start address;
- total cartridge data reads and saturation-update counts.

Executed ARM/Thumb opcode fetches are excluded. The profile targets game-data
demand for the 16 MiB D1 ROM window, not the original GBA instruction stream.
The schema version is part of checkpoint identity; v1 mixed instruction/data
checkpoints are rejected by the v2 runner.

The exact-address table occupies 64 MiB in the mGBA process. Checkpoints export
only nonzero addresses as sorted offset/count pairs. Cartridge mirror windows
normalize to the same physical ROM offset. No timestamps or per-read disk logs
are generated.

## What is counted

The pinned patch records cartridge data-read start addresses in mGBA's
GBALoad8, GBALoad16 and GBALoad32 handlers. It also instruments the separate
`LOAD_CART` macro used by `GBALoadMultiple()`, recording each word read by
ARM block-transfer instructions. DMA source transfers use the CPU's
`load16`/`load32` handlers, so those reads are included through the scalar
hooks. ARM/Thumb instruction fetches are not instrumented.

The counters report logical emulated data-read starts, not physical GBA bus
micro-operations. Scalar and block-transfer words each increment one count
at their actual aligned start address. DMA transfers are counted when their
source reads pass through the CPU memory load handlers. Unaligned 16/32-bit
loads are attributed to the aligned memory-read start used by mGBA.
Cartridge mirror windows normalize to one physical 16 MiB ROM offset. The runner disables speculative idle-loop
lookahead so it cannot add reads the game did not execute.

D1 calculator page-fault counters have different semantics: a resident page
can be read many times without another TLB fault. D1 fault counters measure
residency misses/reloads, not per-CPU-access frequency. Do not combine them
with mGBA per-read counts.

## Input qualification and movie scopes

The Japanese ROM must match SHA-1:

    6c5404a1effb17f481f352181d0f1c61a2765c5d

The parser accepts two explicitly different scopes.

### Full 100% run

A full-run manifest must declare:
- scope = "full-run";
- goal = "100%";
- verification_status = "verified";
- region = "JP";
- starting_state = "power_on";
- bios_mode = "skip";
- rom_sha1, movie_sha256, author and source_url.

The manifest is a provenance gate, not an independent route verifier. The
person supplying it must ensure the BK2 is actually a verified full 100% route.
A fast-completion or opening-segment movie must never be relabeled as 100%.

### Published opening-segment smoke tests

The two supplied TASVideos BK2s are accepted only as opening-segment inputs:

| TASVideos file ID | Clip | Frames |
|---|---|---:|
| 637852173689250849 | Improved opening segment | 18,653 |
| 637849923224841720 | Earlier first-five-minute segment | 19,043 |

Their manifest must use scope = "opening-segment",
goal = "glitchless-opening" and verification_status = "published". The parser
pins each file ID to its published frame count and canonical TASVideos URL.
Neither clip represents a full-game route or 100% completion. The improved
file is the preferred opening smoke test; the earlier file is retained as a
comparison fixture.

## Run inputs

The workflow supports two modes:
- private-assets: supply a Japanese 100% BK2 and matching manifest as paths in
  the private assets repository;
- tasvideos-opening: choose one of the two published file IDs. CI downloads
  the BK2 and creates a scoped provenance manifest for it.

The Japanese ROM remains in the private assets repository. Do not commit or
upload the ROM, BK2, normalized input stream or plaintext mGBA savestate.

Locally, normalize a supplied movie with:

    python3 tools/mgba-rom-stats/parse_bk2.py \
      --rom /private/baserom_jp.gba \
      --movie /private/minish-cap.bk2 \
      --tas-manifest /private/minish-cap.json \
      --output-dir build/jp-tas-input

The generated input stream contains two bytes per GBA frame. Its JSON manifest
records the ROM/movie/input hashes, source identity, scope and frame count.

## Pinned mGBA instrumentation

patch_mgba.py modifies a clean checkout of mGBA commit
134f58970928c8459f628e931f8ce00e70c4912f. It refuses to patch a different
revision or an ambiguous source anchor.

Build:

    git clone https://github.com/mgba-emu/mgba.git build/mgba-src
    git -C build/mgba-src checkout 134f58970928c8459f628e931f8ce00e70c4912f
    python3 tools/mgba-rom-stats/patch_mgba.py build/mgba-src --tmc-source "$PWD"
    cmake -S build/mgba-src -B build/mgba-build \
      -DCMAKE_BUILD_TYPE=Release \
      -DLIBMGBA_ONLY=ON -DM_CORE_GBA=ON -DM_CORE_GB=OFF \
      -DENABLE_DEBUGGERS=OFF -DENABLE_SCRIPTING=OFF \
      -DBUILD_STATIC=ON -DBUILD_SHARED=OFF \
      -DTMC_BUILD_ROM_STATS=ON \
      -DTMC_ROM_STATS_SOURCE="$PWD/tools/mgba-rom-stats"
    cmake --build build/mgba-build --target tmc-mgba-romstats --parallel 2
    build/mgba-build/tmc-mgba-romstats --self-test

The self-test first initializes an mGBA GBA core with a synthetic ROM and calls
`GBALoadMultiple()` for three selected registers. It verifies the loaded
register values and exactly one counted data read at each word address
(`0x100`, `0x104`, `0x108`). This exercises the same `LOAD_CART` macro
used by ARM block transfers, rather than only calling the counter hook directly.
It then checks mirror aliasing, SRAM-region exclusion, page/address counts and
a statistics export/import round trip.

## Checkpoint and automatic continuation

Each checkpoint is a coherent trio:
- mGBA serialized core state at a deterministic frame boundary;
- cumulative page and exact-address counters;
- progress.ini with the exact next input frame, mGBA frame count, ROM/movie/
  normalized-input/manifest hashes, mGBA commit, RTC setting, schema and
  payload integrity values.

The runner saves at configured intervals and at the end of a selected chunk.
On SIGINT/SIGTERM it finishes the current emulated frame, saves the matching
state/counters and publishes the exact next input cursor. The CI workflow then
encrypts the bundle using AES-256-GCM with the TAS_CHECKPOINT_KEY secret and
uploads checkpoint.enc only. The ROM, movie, normalized input and plaintext
savestate/statistics payload are not uploaded.

The separate continuation supervisor listens for completion of the TAS
workflow. It authenticates the current run's checkpoint and dispatches a new
TAS workflow on a fresh GitHub runner, passing the completed run ID as
resume_run_id. If the interrupted run could not publish a new artifact, the
supervisor falls back to the parent run's last authenticated checkpoint.
No-progress retries are bounded.

A hard runner-host loss before its checkpoint is encrypted and uploaded cannot
preserve volatile state. In that case the successor resumes from the latest
successfully uploaded checkpoint, which may precede the interruption. The
implementation does not claim recovery of a checkpoint that was never
published as a durable artifact.

GitHub only activates workflow_run supervisors and workflow_dispatch workflows
that exist on the repository default branch. This PR branch targets fx-cg50;
automatic cross-run continuation becomes active only after both TAS workflow
files are also present on the default branch.

Required repository configuration:
- variable ASSETS_REPO pointing to the private ROM-assets repository;
- secret ASSETS_TOKEN with read access to that repository;
- secret TAS_CHECKPOINT_KEY containing a random 32-byte AES-256 key encoded as
  64 hexadecimal characters;
- private Japanese ROM baserom_jp.gba matching the required SHA-1.

## What this does and does not prove

The mGBA runner executes the original Japanese ROM, not the TMC native PC
port or fx-CG50 build. The normalized BK2 stream can also drive the native PC
port by setting `TMC_TAS_INPUT_FILE=inputs.bin`. The feeder writes the
active-low GBA `KEYINPUT` mask immediately before the engine's
`ReadKeyInput()` poll, bypassing SDL input edges, and is compiled only for
the native PC port. Set `TMC_ROM_TOUCH_LOG` to collect native first-touch page coverage.
That mprotect logger records whether a page was touched (and its first play
frame), not total access frequency or exact-address counts.

Use mGBA for original-ROM data-read frequency, native replay for port-specific
gameplay/page-coverage regression, and the physical fx-CG50 for D1 residency
and storage behavior. A CI run comparing native-port milestones and page
coverage with the mGBA reference remains a verification gate.

The opening clips are for early integration only. A full Japanese 100% BK2
and a verified manifest are still needed for whole-game input coverage and
full-run access statistics.

Before trusting a full run, prove split-run determinism: compare an
uninterrupted N-frame run against K frames + checkpoint/restore + N-K frames.
Final mGBA state, frame cursor, page counts, exact-address counts and total
data reads must match. Also test an intentionally interrupted Actions job
and confirm its successor restores the latest published checkpoint.

The workflow_run supervisor must be present on the repository's default
branch before automatic continuation is active. A runner killed before a new
checkpoint is encrypted and uploaded can resume only from the previous durable
artifact; unuploaded in-memory work cannot be recovered.
