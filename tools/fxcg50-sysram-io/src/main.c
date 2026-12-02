/*
 * fx-CG50 SYSRAM-IO probe: does the OS touch the upper DRAM Picori uses
 * (0x8c4e0000..0x8c800000) while files are read from storage memory?
 *
 * RAMCheck showed the region keeps its contents while nothing else runs.
 * Picori fills it with game state and the D1 page cache while it reads
 * /Picori.pak through the OS. This probe:
 *   1. fills the region (through its uncached P2 alias) with a pattern
 *      derived from each word's address;
 *   2. reads /Picori.pak sequentially in 4 KiB chunks, then 2,000 random
 *      4 KiB reads with fseek, as the pager does;
 *   3. verifies the pattern and records every 4 KiB block that changed;
 *   4. only then writes /SYSRAM-IO.TXT (and shows the result on screen).
 * It does not run any game code. The region's old contents are discarded.
 */
#include <gint/display.h>
#include <gint/keyboard.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define P1_BASE 0x8c4e0000u
#define P2_BASE 0xac4e0000u
#define P1_END 0x8c800000u
#define BYTES (P1_END - P1_BASE)
#define BLOCK 4096u
#define BLOCKS (BYTES / BLOCK)
#define PAK "/Picori.pak"
#define REPORT "/SYSRAM-IO.TXT"

static char sLog[6144];
static size_t sLen;
static uint8_t sBuf[BLOCK];
static uint16_t sBad[BLOCKS]; /* changed words per block */

static void Log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(sLog + sLen, sizeof(sLog) - sLen, fmt, ap);
    va_end(ap);
    if (n > 0)
        sLen += (size_t)n < sizeof(sLog) - sLen ? (size_t)n : sizeof(sLog) - sLen - 1;
}

static inline uint32_t Pattern(uint32_t p1) {
    return p1 ^ 0xA5C35A3Cu ^ (p1 << 13);
}

static void Fill(void) {
    volatile uint32_t* w = (volatile uint32_t*)P2_BASE;
    for (uint32_t i = 0; i < BYTES / 4; i++)
        w[i] = Pattern(P1_BASE + i * 4);
}

static uint32_t Verify(uint32_t* firstAddr, uint32_t* firstGot) {
    volatile uint32_t* w = (volatile uint32_t*)P2_BASE;
    uint32_t bad = 0;
    *firstAddr = 0;
    memset(sBad, 0, sizeof(sBad));
    for (uint32_t i = 0; i < BYTES / 4; i++) {
        uint32_t a = P1_BASE + i * 4, v = w[i];
        if (v != Pattern(a)) {
            if (!bad) {
                *firstAddr = a;
                *firstGot = v;
            }
            bad++;
            uint32_t b = (a - P1_BASE) / BLOCK;
            if (sBad[b] < 0xffff)
                sBad[b]++;
        }
    }
    return bad;
}

static void Status(const char* s) {
    dclear(C_BLACK);
    dtext(4, 4, C_WHITE, "SYSRAM-IO probe");
    dtext(4, 24, C_WHITE, s);
    dupdate();
}

static void ReportBlocks(void) {
    uint32_t runStart = 0, runLen = 0, runs = 0;
    for (uint32_t b = 0; b <= BLOCKS; b++) {
        int isBad = b < BLOCKS && sBad[b];
        if (isBad) {
            if (!runLen)
                runStart = b;
            runLen++;
        } else if (runLen) {
            if (runs < 40)
                Log("CHANGED %08X-%08X blocks=%u\n", (unsigned)(P1_BASE + runStart * BLOCK),
                    (unsigned)(P1_BASE + (runStart + runLen) * BLOCK - 1), (unsigned)runLen);
            runs++;
            runLen = 0;
        }
    }
    Log("CHANGED_RUNS=%u\n", (unsigned)runs);
}

int main(void) {
    Log("== FXCG50 SYSRAM-IO PROBE ==\nFORMAT=1\nREGION=%08X-%08X\n", (unsigned)P1_BASE, (unsigned)(P1_END - 1));

    /* 0: control. Fill and verify with no file I/O in between. */
    Status("control: fill + verify");
    uint32_t fa = 0, fg = 0;
    Fill();
    uint32_t bad0 = Verify(&fa, &fg);
    Log("CONTROL_BAD_WORDS=%u\n", (unsigned)bad0);

    /* 1: open the pak and read it end to end. */
    Status("sequential read of /Picori.pak");
    Fill();
    FILE* f = fopen(PAK, "rb");
    if (!f) {
        Log("OPEN=FAIL (copy Picori.pak to the root of storage memory)\n");
    } else {
        unsigned long total = 0;
        size_t n;
        while ((n = fread(sBuf, 1, sizeof(sBuf), f)) > 0)
            total += n;
        Log("OPEN=PASS SEQ_BYTES=%lu\n", total);
        uint32_t bad1 = Verify(&fa, &fg);
        Log("SEQ_BAD_WORDS=%u FIRST=%08X GOT=%08X WANT=%08X\n", (unsigned)bad1, (unsigned)fa, (unsigned)fg,
            (unsigned)Pattern(fa));
        if (bad1)
            ReportBlocks();

        /* 2: random 4 KiB reads, as the pager does. */
        Status("random reads of /Picori.pak");
        Fill();
        uint32_t x = 12345;
        unsigned long ok = 0;
        for (int i = 0; i < 2000; i++) {
            x = x * 1103515245u + 12345u;
            long off = (long)((x >> 8) % (total > BLOCK ? total - BLOCK : 1));
            if (fseek(f, off, SEEK_SET) == 0 && fread(sBuf, 1, BLOCK, f) == BLOCK)
                ok++;
        }
        Log("RANDOM_READS_OK=%lu/2000\n", ok);
        /* Save what we have: the next stage may reset the calculator. */
        {
            FILE* r0 = fopen(REPORT, "w");
            if (r0) {
                fwrite(sLog, 1, sLen, r0);
                static const char kStage3[] = "STAGE3=STARTED (a reset here means fread into upper DRAM fails)\n";
                fwrite(kStage3, 1, sizeof(kStage3) - 1, r0);
                fclose(r0);
            }
        }

        /* 3: fread straight into upper DRAM (P1), as Picori's pager did:
         * sequential 4 KiB reads into rotating destinations, then random
         * reads. The data is checked against a copy read into add-in RAM. */
        Status("reads INTO upper DRAM");
        unsigned long into = 0, mismatch = 0;
        rewind(f);
        for (uint32_t i = 0; i < 1500; i++) {
            uint8_t* dst = (uint8_t*)(uintptr_t)(0x8c600000u + (i % 256) * BLOCK);
            long off = (long)i * BLOCK;
            if (fseek(f, off, SEEK_SET) != 0 || fread(dst, 1, BLOCK, f) != BLOCK)
                break;
            if (fseek(f, off, SEEK_SET) != 0 || fread(sBuf, 1, BLOCK, f) != BLOCK)
                break;
            if (memcmp(dst, sBuf, BLOCK))
                mismatch++;
            into++;
        }
        for (int i = 0; i < 1000; i++) {
            x = x * 1103515245u + 12345u;
            long off = (long)((x >> 8) % (total > BLOCK ? total - BLOCK : 1));
            uint8_t* dst = (uint8_t*)(uintptr_t)(0x8c658000u + (uint32_t)(i % 300) * BLOCK + (x & 0x7fc));
            if (fseek(f, off, SEEK_SET) != 0 || fread(dst, 1, 2048, f) != 2048)
                break;
            into++;
        }
        Log("STAGE3 INTO_UPPER_DRAM_READS=%lu DATA_MISMATCH=%lu\n", into, mismatch);
        fclose(f);
        uint32_t bad2 = Verify(&fa, &fg);
        Log("RANDOM_BAD_WORDS=%u FIRST=%08X GOT=%08X WANT=%08X\n", (unsigned)bad2, (unsigned)fa, (unsigned)fg,
            (unsigned)Pattern(fa));
        if (bad2)
            ReportBlocks();
        Log("RESULT=%s\n", (bad0 || bad1 || bad2) ? "CHANGED" : "INTACT");
    }

    Status("writing /SYSRAM-IO.TXT");
    FILE* r = fopen(REPORT, "w");
    int saved = r && fwrite(sLog, 1, sLen, r) == sLen;
    if (r)
        fclose(r);

    dclear(C_BLACK);
    dtext(4, 4, C_WHITE, "SYSRAM-IO probe done");
    dtext(4, 24, saved ? C_GREEN : C_RED, saved ? "Report: /SYSRAM-IO.TXT" : "Could not save the report");
    dtext(4, 44, C_WHITE, strstr(sLog, "RESULT=INTACT") ? "Region intact" : "See report");
    dtext(4, 214, C_WHITE, "Press any key to exit");
    dupdate();
    getkey();
    return 0;
}
