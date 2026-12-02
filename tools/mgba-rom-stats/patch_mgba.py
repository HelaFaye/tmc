#!/usr/bin/env python3
"""Apply the TMC ROM-read counter hook to one pinned mGBA source checkout."""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

MGBA_COMMIT = "134f58970928c8459f628e931f8ce00e70c4912f"

HEADER = r"""#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TMC_MGBA_ROM_STATS_ROM_BYTES 0x01000000u
#define TMC_MGBA_ROM_STATS_PAGE_SHIFT 12u
#define TMC_MGBA_ROM_STATS_PAGE_COUNT (TMC_MGBA_ROM_STATS_ROM_BYTES >> TMC_MGBA_ROM_STATS_PAGE_SHIFT)

bool tmcMGbaRomStatsEnable(void);
void tmcMGbaRomStatsReset(void);
void tmcMGbaRomStatsRecord(uint32_t gbaAddress);
uint64_t tmcMGbaRomStatsTotalReads(void);
size_t tmcMGbaRomStatsExport(uint8_t* destination, size_t capacity);
bool tmcMGbaRomStatsImport(const uint8_t* source, size_t length);
"""

MEMORY_IMPL = r"""
#ifdef TMC_MGBA_ROM_STATS
static uint32_t sTmcRomPageReads[TMC_MGBA_ROM_STATS_PAGE_COUNT];
static uint32_t* sTmcRomAddressReads;
static uint64_t sTmcRomTotalReads;
static uint64_t sTmcRomSaturatedUpdates;

static void _tmcRomPut32(uint8_t* p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static void _tmcRomPut64(uint8_t* p, uint64_t v) {
	_tmcRomPut32(p, (uint32_t)v);
	_tmcRomPut32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t _tmcRomGet32(const uint8_t* p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t _tmcRomGet64(const uint8_t* p) {
	return (uint64_t)_tmcRomGet32(p) | ((uint64_t)_tmcRomGet32(p + 4) << 32);
}

static void _tmcRomIncrement(uint32_t* value) {
	if (*value != UINT32_MAX) {
		++*value;
	} else if (sTmcRomSaturatedUpdates != UINT64_MAX) {
		++sTmcRomSaturatedUpdates;
	}
}

bool tmcMGbaRomStatsEnable(void) {
	if (!sTmcRomAddressReads) {
		sTmcRomAddressReads = calloc(TMC_MGBA_ROM_STATS_ROM_BYTES, sizeof(uint32_t));
	}
	return sTmcRomAddressReads != NULL;
}

void tmcMGbaRomStatsReset(void) {
	memset(sTmcRomPageReads, 0, sizeof(sTmcRomPageReads));
	if (sTmcRomAddressReads) {
		memset(sTmcRomAddressReads, 0,
		       (size_t)TMC_MGBA_ROM_STATS_ROM_BYTES * sizeof(uint32_t));
	}
	sTmcRomTotalReads = 0;
	sTmcRomSaturatedUpdates = 0;
}

void tmcMGbaRomStatsRecord(uint32_t gbaAddress) {
	if (!sTmcRomAddressReads || gbaAddress < 0x08000000u ||
	    gbaAddress >= 0x0E000000u) {
		return;
	}
	/* The GBA exposes 32 MiB cartridge windows. Minish Cap's ROM is 16 MiB;
	 * 0x08/0x0A/0x0C/0x0E aliases resolve to the same underlying offset. */
	uint32_t offset = gbaAddress & 0x01FFFFFFu;
	if (offset >= TMC_MGBA_ROM_STATS_ROM_BYTES) {
		return;
	}
	_tmcRomIncrement(&sTmcRomPageReads[offset >> TMC_MGBA_ROM_STATS_PAGE_SHIFT]);
	_tmcRomIncrement(&sTmcRomAddressReads[offset]);
	if (sTmcRomTotalReads != UINT64_MAX) {
		++sTmcRomTotalReads;
	}
}

uint64_t tmcMGbaRomStatsTotalReads(void) {
	return sTmcRomTotalReads;
}

/* Sparse v1 export:
 *   magic[8], version u32, ROM bytes u32, page count u32,
 *   total reads u64, saturated updates u64, address-entry count u32,
 *   page counters[4096] u32, then sorted (ROM offset u32, count u32) pairs.
 * All integers are little-endian. Query with destination=NULL for exact size. */
size_t tmcMGbaRomStatsExport(uint8_t* destination, size_t capacity) {
	if (!sTmcRomAddressReads) {
		return 0;
	}
	uint32_t entries = 0;
	for (uint32_t i = 0; i < TMC_MGBA_ROM_STATS_ROM_BYTES; ++i) {
		entries += sTmcRomAddressReads[i] != 0;
	}
	const size_t headerSize = 40;
	const size_t pagesSize = (size_t)TMC_MGBA_ROM_STATS_PAGE_COUNT * sizeof(uint32_t);
	const size_t required = headerSize + pagesSize + (size_t)entries * 8;
	if (!destination || capacity < required) {
		return required;
	}

	memcpy(destination, "TMGAST01", 8);
	_tmcRomPut32(destination + 8, 1);
	_tmcRomPut32(destination + 12, TMC_MGBA_ROM_STATS_ROM_BYTES);
	_tmcRomPut32(destination + 16, TMC_MGBA_ROM_STATS_PAGE_COUNT);
	_tmcRomPut64(destination + 20, sTmcRomTotalReads);
	_tmcRomPut64(destination + 28, sTmcRomSaturatedUpdates);
	_tmcRomPut32(destination + 36, entries);

	uint8_t* pageOut = destination + headerSize;
	for (uint32_t i = 0; i < TMC_MGBA_ROM_STATS_PAGE_COUNT; ++i) {
		_tmcRomPut32(pageOut + i * 4, sTmcRomPageReads[i]);
	}
	uint8_t* entryOut = pageOut + pagesSize;
	for (uint32_t i = 0; i < TMC_MGBA_ROM_STATS_ROM_BYTES; ++i) {
		uint32_t count = sTmcRomAddressReads[i];
		if (!count) {
			continue;
		}
		_tmcRomPut32(entryOut, i);
		_tmcRomPut32(entryOut + 4, count);
		entryOut += 8;
	}
	return required;
}

bool tmcMGbaRomStatsImport(const uint8_t* source, size_t length) {
	const size_t headerSize = 40;
	const size_t pagesSize = (size_t)TMC_MGBA_ROM_STATS_PAGE_COUNT * sizeof(uint32_t);
	if (!source || length < headerSize + pagesSize ||
	    memcmp(source, "TMGAST01", 8) != 0 ||
	    _tmcRomGet32(source + 8) != 1 ||
	    _tmcRomGet32(source + 12) != TMC_MGBA_ROM_STATS_ROM_BYTES ||
	    _tmcRomGet32(source + 16) != TMC_MGBA_ROM_STATS_PAGE_COUNT ||
	    !tmcMGbaRomStatsEnable()) {
		return false;
	}
	uint32_t entries = _tmcRomGet32(source + 36);
	size_t expected = headerSize + pagesSize + (size_t)entries * 8;
	if (entries > TMC_MGBA_ROM_STATS_ROM_BYTES || expected != length) {
		return false;
	}

	tmcMGbaRomStatsReset();
	sTmcRomTotalReads = _tmcRomGet64(source + 20);
	sTmcRomSaturatedUpdates = _tmcRomGet64(source + 28);
	const uint8_t* pageIn = source + headerSize;
	for (uint32_t i = 0; i < TMC_MGBA_ROM_STATS_PAGE_COUNT; ++i) {
		sTmcRomPageReads[i] = _tmcRomGet32(pageIn + i * 4);
	}
	const uint8_t* entryIn = pageIn + pagesSize;
	uint32_t previous = 0;
	for (uint32_t i = 0; i < entries; ++i, entryIn += 8) {
		uint32_t offset = _tmcRomGet32(entryIn);
		uint32_t count = _tmcRomGet32(entryIn + 4);
		if (offset >= TMC_MGBA_ROM_STATS_ROM_BYTES || !count ||
		    (i && offset <= previous)) {
			tmcMGbaRomStatsReset();
			return false;
		}
		sTmcRomAddressReads[offset] = count;
		previous = offset;
	}
	return true;
}
#endif /* TMC_MGBA_ROM_STATS */
"""

def replace_once(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    count = text.count(old)
    if count != 1:
        raise RuntimeError("%s: expected one patch anchor, found %d: %r" % (path, count, old[:80]))
    path.write_text(text.replace(old, new), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("mgba_source", type=Path)
    parser.add_argument("--tmc-source", type=Path, required=True)
    parser.add_argument("--expected-commit", default=MGBA_COMMIT)
    args = parser.parse_args()

    source = args.mgba_source.resolve()
    tmc = args.tmc_source.resolve()
    actual = subprocess.check_output(
        ["git", "-C", str(source), "rev-parse", "HEAD"], text=True
    ).strip()
    if actual != args.expected_commit:
        raise SystemExit("mGBA source pin mismatch: expected %s, got %s" % (args.expected_commit, actual))

    include_dir = source / "include/mgba/internal/gba"
    header_path = include_dir / "romstats.h"
    if header_path.exists():
        raise SystemExit("refusing to overwrite existing mGBA romstats.h")
    header_path.write_text(HEADER, encoding="utf-8")

    memory = source / "src/gba/memory.c"
    replace_once(
        memory,
        "#include <mgba/internal/gba/memory.h>\n",
        "#include <mgba/internal/gba/memory.h>\n"
        "#ifdef TMC_MGBA_ROM_STATS\n"
        "#include <mgba/internal/gba/romstats.h>\n"
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "#define TMC_RECORD_ROM(address) tmcMGbaRomStatsRecord((address))\n"
        "#else\n"
        "#define TMC_RECORD_ROM(address) ((void)0)\n"
        "#endif\n",
    )
    replace_once(
        memory,
        'mLOG_DEFINE_CATEGORY(GBA_MEM, "GBA Memory", "gba.memory");\n',
        'mLOG_DEFINE_CATEGORY(GBA_MEM, "GBA Memory", "gba.memory");\n' + MEMORY_IMPL + "\n",
    )
    replace_once(
        memory,
        "if ((address & (GBA_SIZE_ROM0 - 4)) < memory->romSize) { \\\n"
        "\t\tLOAD_32(value, address & (GBA_SIZE_ROM0 - 4), memory->rom); \\\n",
        "if ((address & (GBA_SIZE_ROM0 - 4)) < memory->romSize) { \\\n"
        "\t\tTMC_RECORD_ROM(address & ~3u); \\\n"
        "\t\tLOAD_32(value, address & (GBA_SIZE_ROM0 - 4), memory->rom); \\\n",
    )
    replace_once(
        memory,
        "\t\tif ((address & (GBA_SIZE_ROM0 - 2)) < memory->romSize) {\n"
        "\t\t\tLOAD_16(value, address & (GBA_SIZE_ROM0 - 2), memory->rom);",
        "if ((address & (GBA_SIZE_ROM0 - 2)) < memory->romSize) {\n"
        "\t\t\tTMC_RECORD_ROM(address & ~1u);\n"
        "\t\t\tLOAD_16(value, address & (GBA_SIZE_ROM0 - 2), memory->rom);",
    )
    replace_once(
        memory,
        "} else if ((address & (GBA_SIZE_ROM0 - 2)) < memory->romSize) {\n"
        "\t\t\tLOAD_16(value, address & (GBA_SIZE_ROM0 - 2), memory->rom);",
        "} else if ((address & (GBA_SIZE_ROM0 - 2)) < memory->romSize) {\n"
        "\t\t\tTMC_RECORD_ROM(address & ~1u);\n"
        "\t\t\tLOAD_16(value, address & (GBA_SIZE_ROM0 - 2), memory->rom);",
    )
    replace_once(
        memory,
        "if ((address & (GBA_SIZE_ROM0 - 1)) < memory->romSize) {\n"
        "\t\t\tvalue = ((uint8_t*) memory->rom)[address & (GBA_SIZE_ROM0 - 1)];",
        "if ((address & (GBA_SIZE_ROM0 - 1)) < memory->romSize) {\n"
        "\t\t\tTMC_RECORD_ROM(address);\n"
        "\t\t\tvalue = ((uint8_t*) memory->rom)[address & (GBA_SIZE_ROM0 - 1)];",
    )

    arm = source / "src/arm/arm.c"
    replace_once(
        arm,
        "#include <mgba/internal/arm/arm.h>\n",
        "#include <mgba/internal/arm/arm.h>\n"
        "#ifdef TMC_MGBA_ROM_STATS\n"
        "#include <mgba/internal/gba/romstats.h>\n"
        "#define TMC_RECORD_INSTRUCTION(address) tmcMGbaRomStatsRecord((address))\n"
        "#else\n"
        "#define TMC_RECORD_INSTRUCTION(address) ((void)0)\n"
        "#endif\n",
    )
    # Record the opcode consumed by this interpreter step, not the next
    # address being prefetched. At entry PC is one instruction beyond
    # prefetch[0], so subtract the instruction width before pipeline advance.
    replace_once(
        arm,
        "static inline void ARMStep(struct ARMCore* cpu) {\n"
        "\tuint32_t opcode = cpu->prefetch[0];\n"
        "\tcpu->prefetch[0] = cpu->prefetch[1];",
        "static inline void ARMStep(struct ARMCore* cpu) {\n"
        "\tuint32_t opcode = cpu->prefetch[0];\n"
        "\tTMC_RECORD_INSTRUCTION((uint32_t)cpu->gprs[ARM_PC] - WORD_SIZE_ARM);\n"
        "\tcpu->prefetch[0] = cpu->prefetch[1];",
    )
    replace_once(
        arm,
        "static inline void ThumbStep(struct ARMCore* cpu) {\n"
        "\tuint32_t opcode = cpu->prefetch[0];\n"
        "\tcpu->prefetch[0] = cpu->prefetch[1];",
        "static inline void ThumbStep(struct ARMCore* cpu) {\n"
        "\tuint32_t opcode = cpu->prefetch[0];\n"
        "\tTMC_RECORD_INSTRUCTION((uint32_t)cpu->gprs[ARM_PC] - WORD_SIZE_THUMB);\n"
        "\tcpu->prefetch[0] = cpu->prefetch[1];",
    )

    cmake = source / "CMakeLists.txt"
    cmake_prefix = chr(36) + "{"
    block = f"""
option(TMC_BUILD_ROM_STATS "Build the TMC aggregate ROM-read statistics runner" OFF)
set(TMC_ROM_STATS_SOURCE "" CACHE PATH "Path to the TMC tools/mgba-rom-stats source directory")
if(TMC_BUILD_ROM_STATS)
    if(NOT TARGET {cmake_prefix}BINARY_NAME}})
        message(FATAL_ERROR "TMC_BUILD_ROM_STATS requires the mGBA core library target")
    endif()
    if(NOT EXISTS "{cmake_prefix}TMC_ROM_STATS_SOURCE}}/runner.c")
        message(FATAL_ERROR "TMC_ROM_STATS_SOURCE must point to TMC tools/mgba-rom-stats")
    endif()
    target_compile_definitions({cmake_prefix}BINARY_NAME}} PRIVATE TMC_MGBA_ROM_STATS=1)
    add_executable(tmc-mgba-romstats "{cmake_prefix}TMC_ROM_STATS_SOURCE}}/runner.c")
    target_include_directories(tmc-mgba-romstats PRIVATE "{cmake_prefix}CMAKE_CURRENT_SOURCE_DIR}}/include")
    target_compile_definitions(tmc-mgba-romstats PRIVATE
        "{cmake_prefix}OS_DEFINES}};{cmake_prefix}FEATURE_DEFINES}};{cmake_prefix}FUNCTION_DEFINES}};TMC_MGBA_ROM_STATS=1")
    target_link_libraries(tmc-mgba-romstats PRIVATE {cmake_prefix}BINARY_NAME}} {cmake_prefix}PLATFORM_LIBRARY}})
endif()

"""
    replace_once(cmake,
        "if(BUILD_HEADLESS)\n\tadd_executable(${BINARY_NAME}-headless ",
        block + "if(BUILD_HEADLESS)\n\tadd_executable(${BINARY_NAME}-headless ")
    print("Patched pinned mGBA source %s for TMC ROM-read counters" % actual)
    print("TMC runner source: %s" % (tmc / "tools/mgba-rom-stats"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
