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
 * FORMAT=2 replaces steps 2-3 (they called the file system from the gint
 * world, which is unsafe) with what Picori does during play (2026-12-08: a log-file
 * write during play reset the calculator, file reads did not):
 *   W0. world switches with no file work;
 *   W1. 200 appends to /SYSRAM-W.TMP (fopen "a", ~100 bytes, fclose), as the
 *       old boot log did;
 *   W2. 50 rewrites of an 8 KiB /SYSRAM-W.SAV, as a game save does;
 *   W3. one 256 KiB write, then the three scratch files removed;
 * each from a freshly filled region, each verified, every file call inside
 * gint_world_switch() on its own stack. The partial report is saved before
 * each stage, so a reset still says which stage it was in. The scratch files
 * are the only storage writes besides the report.
 * It does not run any game code. The region's old contents are discarded.
 */
#include <gint/gint.h>
#include <gint/kmalloc.h>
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

/* ---- FORMAT=2: OS-world write stages ---- */

#define OS_STACK (48 * 1024)
static uint8_t* sOsStack;
static int (*sOsFn)(void*);
static void* sOsArg;

int ProbeCallOnStack(int (*fn)(void*), void* arg, void* top);
__asm__(".section .text\n"
        "	.align 2\n"
        "	.global _ProbeCallOnStack\n"
        "_ProbeCallOnStack:\n"
        "	mov.l	r14, @-r15\n"
        "	sts.l	pr, @-r15\n"
        "	mov	r15, r14\n"
        "	mov	r6, r15\n"
        "	jsr	@r4\n"
        "	mov	r5, r4\n"
        "	mov	r14, r15\n"
        "	lds.l	@r15+, pr\n"
        "	rts\n"
        "	mov.l	@r15+, r14\n");

static int SwitchOnStack(void* unused) {
    (void)unused;
    return gint_world_switch(GINT_CALL(sOsFn, sOsArg));
}

/* Run fn(arg) in the OS world on a 48 KiB stack, as Picori's Fxcg_OsCall. */
static int OsCall(int (*fn)(void*), void* arg) {
    if (!sOsStack)
        sOsStack = kmalloc(OS_STACK, "_uram");
    sOsFn = fn;
    sOsArg = arg;
    if (!sOsStack)
        return gint_world_switch(GINT_CALL(fn, arg));
    return ProbeCallOnStack(SwitchOnStack, NULL, sOsStack + OS_STACK);
}

static int SaveReportOs(void* stage) {
    FILE* r = fopen(REPORT, "w");
    if (!r)
        return -1;
    fwrite(sLog, 1, sLen, r);
    if (stage) {
        char line[96];
        int n = snprintf(line, sizeof(line), "STAGE %s STARTED (a reset here: that stage)\n", (const char*)stage);
        fwrite(line, 1, (size_t)n, r);
    }
    fclose(r);
    return 0;
}

static int NothingOs(void* unused) {
    (void)unused;
    return 0;
}

static int AppendOs(void* i) {
    FILE* f = fopen("/SYSRAM-W.TMP", "a");
    if (!f)
        return -1;
    char line[112];
    int n = snprintf(line, sizeof(line), "frame %d ticks=%d draw=%d fetches=266 evictions=0 upcalls=2 padding-to-100-bytes\n",
                     (int)(intptr_t)i, (int)(intptr_t)i * 15, (int)(intptr_t)i * 14);
    size_t w = fwrite(line, 1, (size_t)n, f);
    fclose(f);
    return w == (size_t)n ? 0 : -1;
}

static int WriteFileOs(void* arg) {
    const uint32_t* a = arg; /* [0] = path index, [1] = bytes */
    FILE* f = fopen(a[0] ? "/SYSRAM-W.BIG" : "/SYSRAM-W.SAV", "wb");
    if (!f)
        return -1;
    uint32_t left = a[1], seed = left;
    while (left) {
        uint32_t n = left < BLOCK ? left : BLOCK;
        for (uint32_t k = 0; k < n; k++)
            sBuf[k] = (uint8_t)((seed = seed * 1103515245u + 12345u) >> 16);
        if (fwrite(sBuf, 1, n, f) != n) {
            fclose(f);
            return -1;
        }
        left -= n;
    }
    fclose(f);
    return 0;
}

static int RemoveOs(void* unused) {
    (void)unused;
    int a = remove("/SYSRAM-W.TMP"), b = remove("/SYSRAM-W.SAV"), c = remove("/SYSRAM-W.BIG");
    return (a == 0) + (b == 0) * 2 + (c == 0) * 4;
}

static void EndStage(const char* name) {
    uint32_t fa = 0, fg = 0;
    uint32_t bad = Verify(&fa, &fg);
    Log("%s_BAD_WORDS=%u FIRST=%08X GOT=%08X WANT=%08X\n", name, (unsigned)bad, (unsigned)fa, (unsigned)fg,
        (unsigned)Pattern(fa));
    if (bad)
        ReportBlocks();
}

static void WriteStages(void) {
    Log("FORMAT2_WRITE_STAGES\n");

    Status("W0: 200 world switches");
    OsCall(SaveReportOs, (void*)"W0");
    Fill();
    for (int i = 0; i < 200; i++)
        OsCall(NothingOs, NULL);
    EndStage("W0_SWITCH");

    Status("W1: 200 log appends");
    OsCall(SaveReportOs, (void*)"W1");
    Fill();
    int fails = 0;
    for (int i = 0; i < 200; i++)
        fails += OsCall(AppendOs, (void*)(intptr_t)i) != 0;
    Log("W1_APPEND_FAILS=%d\n", fails);
    EndStage("W1_APPEND");

    Status("W2: 50 x 8 KiB save rewrites");
    OsCall(SaveReportOs, (void*)"W2");
    Fill();
    fails = 0;
    for (int i = 0; i < 50; i++) {
        uint32_t a[2] = { 0, 8192 };
        fails += OsCall(WriteFileOs, a) != 0;
    }
    Log("W2_SAVE_FAILS=%d\n", fails);
    EndStage("W2_SAVE");

    Status("W3: 256 KiB write + removes");
    OsCall(SaveReportOs, (void*)"W3");
    Fill();
    uint32_t a[2] = { 1, 256 * 1024 };
    Log("W3_BIG=%s\n", OsCall(WriteFileOs, a) == 0 ? "PASS" : "FAIL");
    Log("W3_REMOVED_MASK=%d\n", OsCall(RemoveOs, NULL));
    EndStage("W3_BIG");
}

int main(void) {
    Log("== FXCG50 SYSRAM-IO PROBE ==\nFORMAT=2\nREGION=%08X-%08X\n", (unsigned)P1_BASE, (unsigned)(P1_END - 1));

    /* 0: control. Fill and verify with no file I/O in between. */
    Status("control: fill + verify");
    uint32_t fa = 0, fg = 0;
    Fill();
    uint32_t bad0 = Verify(&fa, &fg);
    Log("CONTROL_BAD_WORDS=%u\n", (unsigned)bad0);

    /* FORMAT=1's read stages called BFile from the gint world, which is
     * unsafe (docs/fx-cg50-findings.md); Picori's reads through the OS world
     * have since run on hardware without a reset. FORMAT=2 tests writes. */
    WriteStages();
    Log("RESULT=%s\n", strstr(sLog, "CHANGED_RUNS") ? "CHANGED" : "INTACT");

    Status("writing /SYSRAM-IO.TXT");
    int saved = OsCall(SaveReportOs, NULL) == 0;

    dclear(C_BLACK);
    dtext(4, 4, C_WHITE, "SYSRAM-IO probe done");
    dtext(4, 24, saved ? C_GREEN : C_RED, saved ? "Report: /SYSRAM-IO.TXT" : "Could not save the report");
    dtext(4, 44, C_WHITE, strstr(sLog, "RESULT=INTACT") ? "Region intact" : "See report");
    dtext(4, 214, C_WHITE, "Press any key to exit");
    dupdate();
    getkey();
    return 0;
}
