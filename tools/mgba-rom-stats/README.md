# Japanese Minish Cap ROM-access statistics

This collector stores aggregate counters, not an access trace.

It stores:
- one saturating 32-bit count for each 4 KiB ROM page;
- one saturating 32-bit count for each exact byte address used as a GBA ROM read start;
- total reads and a saturation-event count.

The exact-address table is 64 MiB in the mGBA process. Checkpoints export only nonzero addresses as sorted offset/count pairs. There are no timestamps or per-access records. A read increments exactly one page counter and one exact-address counter. Instruction fetches, normal data reads, and DMA reads through mGBA's GBA load functions are included. Cartridge mirror windows normalize to the same physical ROM offset.

## Inputs and qualification

The collector currently accepts a single-player BizHawk BK2 for GBA, containing Header.txt and Input Log.txt. The movie must start from power-on and use BIOS mode skip, matching the runner. Savestate-anchored movies are rejected.

The Japanese Minish Cap ROM is checked against SHA-1:

6c5404a1effb17f481f352181d0f1c61a2765c5d

The TAS manifest is supplied privately and must explicitly declare:
- schema_version: 1
- goal: "100%"
- verification_status: "verified"
- region: "JP"
- starting_state: "power_on"
- bios_mode: "skip"
- rom_sha1
- movie_sha256
- author
- source_url

The manifest is a provenance gate, not an independent TAS verifier. The person supplying it must ensure the actual movie is a verified 100% route. A public baseline/fastest-completion movie is not a 100% movie and must not be substituted.

Example manifest:

    {
      "schema_version": 1,
      "goal": "100%",
      "verification_status": "verified",
      "region": "JP",
      "starting_state": "power_on",
      "bios_mode": "skip",
      "rom_sha1": "6c5404a1effb17f481f352181d0f1c61a2765c5d",
      "movie_sha256": "<sha256 of the private BK2 file>",
      "author": "<TAS author>",
      "source_url": "<publication or original movie source>"
    }

Run the parser:

    python3 tools/mgba-rom-stats/parse_bk2.py \
      --rom /private/baserom_jp.gba \
      --movie /private/minish-cap-100-percent.bk2 \
      --tas-manifest /private/minish-cap-100-percent.json \
      --output-dir build/jp-tas-input

The two-byte-per-frame inputs.bin and its identity manifest are temporary local inputs. Do not commit or upload them.

## Pinned mGBA instrumentation

patch_mgba.py modifies a clean checkout of mGBA commit
134f58970928c8459f628e931f8ce00e70c4912f. It instruments the interpreter's
ARM/Thumb instruction fetch path and the GBA ROM branches of GBALoad8/16/32.
The standard DMA path calls those GBA load functions, so DMA reads are counted
as well.

Build:

    git clone https://github.com/mgba-emu/mgba.git build/mgba-src
    git -C build/mgba-src checkout 134f58970928c8459f628e931f8ce00e70c4912f
    python3 tools/mgba-rom-stats/patch_mgba.py build/mgba-src --tmc-source "$PWD"
    cmake -S build/mgba-src -B build/mgba-build \
      -DCMAKE_BUILD_TYPE=Release \
      -DLIBMGBA_ONLY=ON -DM_CORE_GBA=ON -DM_CORE_GB=OFF \
      -DTMC_BUILD_ROM_STATS=ON \
      -DTMC_ROM_STATS_SOURCE="$PWD/tools/mgba-rom-stats"
    cmake --build build/mgba-build --target tmc-mgba-romstats --parallel 2
    build/mgba-build/tmc-mgba-romstats --self-test

The self-test verifies that cartridge mirror aliases fold together and that
the compact page/address counter export/import round-trips. A CI build also
checks that the actual instrumentation patch applies and compiles against the
pinned mGBA source.

## Checkpoint and resume model

The runner executes a deterministic fixed-input frame sequence. It records
counters cumulatively and writes periodic checkpoints. A checkpoint is the
coherent set of:
- mGBA serialized core state;
- sparse page/address counters;
- progress.ini with the next input frame, mGBA frame counter, fixed RTC
  policy, ROM/TAS/input hashes, mGBA source commit, schema version and FNV
  integrity checks.

Checkpoint payload filenames include their content digests. New state and
statistics files are written and synced first; progress.ini is atomically
published last. An interrupted write therefore leaves the previous manifest
and its referenced files intact.

A public GitHub repository must not upload plaintext mGBA savestates. The CI
workflow encrypts the complete checkpoint bundle using AES-256-GCM and the
TAS_CHECKPOINT_KEY Actions secret. The upload artifact contains only
checkpoint.enc; it does not contain the ROM, movie, normalized inputs, or
plaintext savestate/counter files.

To resume, manually dispatch the workflow with the previous workflow run ID.
It downloads that run's tmc-jp-100tas-checkpoint artifact, authenticates and
decrypts it, validates every identity hash, and resumes at next_input_frame
without replaying the completed TAS prefix. A job interrupted between periodic
checkpoints loses at most the unfinished interval.

The first validation must compare:
1. an uninterrupted short TAS run;
2. a split run that checkpoints at frame K, exits, restores, then continues.

Compare final mGBA state, frame cursor, page counters, exact-address counters,
and total reads. A full 100% run must not be trusted until this split-run
determinism test passes.
