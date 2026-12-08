/* Reset breadcrumbs (boot-log builds only, TMC_FXCG_BOOTLOG).
 *
 * The calculator resets during start-up without an error screen, so the
 * boot log cannot say what ran last. These crumbs sit in the top 64 KiB of
 * the upper DRAM region (fxcg.ld keeps the game BSS below it) and are
 * written through the uncached P2 alias, so nothing waits in the operand
 * cache when the reset hits. If DRAM keeps its contents across the reset,
 * the next start logs them before doing anything else.
 *
 * fxcg_tlbh.S records every TLB miss it services (TEA and SPC) in a
 * 16-entry ring; C code records its current step. Offsets are shared with
 * the assembly, so keep them in sync. */
#ifndef FXCG_CRUMBS_H
#define FXCG_CRUMBS_H

#define FXCG_CRUMBS_P2 0xac7f0000 /* P2 alias of physical 0x0c7f0000 */
#define FXCG_CRUMBS_MAGIC 0x43524d42 /* "CRMB" */
#define FXCG_CRUMBS_RING 16
/* In-game boot-log lines go to a text ring here instead of the file: an OS
 * call every few frames during play reset the calculator (2026-12-08).
 * The next start appends the ring to PICORI.LOG. Fits the 64 KiB area. */
#define FXCG_LOG_RING 0xF000
#define FXCG_LOG_MAGIC 0x4c4f4752 /* "LOGR" */

#ifndef __ASSEMBLER__
#include <stdint.h>

typedef struct {
    uint32_t magic;    /* 0 */
    uint32_t tlbCount; /* 4: misses through our handler (the ring index) */
    uint32_t step;     /* 8: FXCG_STEP_* */
    uint32_t arg;      /* 12: page, position or frame for the step */
    uint32_t ring[FXCG_CRUMBS_RING][2]; /* 16: TEA, SPC */
    uint32_t pinned;  /* 144 */
    uint32_t ioCount; /* 148: pak reads started */
    uint32_t frames;  /* 152: game frames */
    uint32_t logMagic; /* 156: FXCG_LOG_MAGIC when log[] is in use */
    uint32_t logBytes; /* 160: bytes appended to log[] (wraps) */
    char log[FXCG_LOG_RING]; /* 164: in-game boot-log lines, a ring */
} FxcgCrumbs;

enum {
    FXCG_STEP_BOOT = 1,
    FXCG_STEP_PIN_PAGE,    /* arg = ROM page */
    FXCG_STEP_PAK_SEEK,    /* unused */
    FXCG_STEP_PAK_READ,    /* arg = pak position (lseek + read) */
    FXCG_STEP_PAK_DONE,    /* arg = bytes read */
    FXCG_STEP_INFLATE,     /* arg = frame address */
    FXCG_STEP_INFLATE_DONE,
    FXCG_STEP_LOG_WRITE,
    FXCG_STEP_LOG_DONE,
    FXCG_STEP_PINNED_ALL,
    FXCG_STEP_LOAD_ROM,
    FXCG_STEP_GAME,        /* arg = frame number */
    FXCG_STEP_OS_CALL,     /* arg = function run in the OS world (fxcg_os.c) */
    FXCG_STEP_FAULT,       /* arg = ROM page the window faulted on */
    FXCG_STEP_OS_RETURNED, /* arg = function: back from the OS world */
};

#if defined(TMC_FXCG_BOOTLOG) && defined(FXCG_ROM_HOST)
extern FxcgCrumbs gFxcgHostCrumbs; /* host harness: plain memory */
#define FXCG_CRUMBS ((volatile FxcgCrumbs*)&gFxcgHostCrumbs)
#define FXCG_CRUMB(s, a) (FXCG_CRUMBS->step = (s), FXCG_CRUMBS->arg = (uint32_t)(a))
#elif defined(TMC_FXCG_BOOTLOG)
#define FXCG_CRUMBS ((volatile FxcgCrumbs*)FXCG_CRUMBS_P2)
#define FXCG_CRUMB(s, a) (FXCG_CRUMBS->step = (s), FXCG_CRUMBS->arg = (uint32_t)(a))
#else
#define FXCG_CRUMB(s, a) ((void)0)
#endif

#endif /* __ASSEMBLER__ */
#endif
