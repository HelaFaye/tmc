/* fx-CG50 frontend, game side: VBlankIntrWait, input into KEYINPUT and the
 * 240x160 -> 336x224 scaler. The PC equivalent is port_main.c and the SDL
 * half of port_bios.c; see docs/fx-cg50-port-plan.md (Phase 1, D3, D5). */
#include "port_target.h"
#include "global.h"
#include "gba/io_reg.h"
#include "port_gba_mem.h"
#include "port_hdma.h"
#include "port_rom.h"
#include "virtuappu.h"
#include "cpu/mode1.h"
#include "fxcg_rom.h"
#include "entity.h"
#include "fxcg_sys.h"
#include "fxcg_crumbs.h"
#include <string.h>
#include <stddef.h>
#ifdef TMC_FXCG_PPU_BENCH
#include "fxcg_ppu_bench.h"
#endif

extern void AgbMain(void);
extern void VBlankIntr(void);

/* VirtuaPPU renders 240x160 ABGR8888. Scale by 1.4 to 336x224 (each group of
 * five source pixels becomes seven: the 2nd and 4th are doubled) and centre
 * it on the 396x224 screen (D3). */
#define OUT_W 336
#define OUT_H 224
#define OUT_X ((FXCG_SCREEN_W - OUT_W) / 2)

static u8 sSrcY[OUT_H];
/* GBA line `line` becomes output rows sFirstY[line] .. + sRows[line] - 1
 * (one or two: every five source lines become seven). */
static u8 sFirstY[MODE1_GBA_HEIGHT];
static u8 sRows[MODE1_GBA_HEIGHT];

static void InitScaler(void) {
    for (int y = 0; y < OUT_H; y++)
        sSrcY[y] = (u8)(y * 5 / 7);
    memset(sRows, 0, sizeof(sRows));
    for (int y = OUT_H - 1; y >= 0; y--) {
        sFirstY[sSrcY[y]] = (u8)y;
        sRows[sSrcY[y]]++;
    }
    Fxcg_Clear();
    /* Point the PPU at the game's GBA memories, as Port_PPU_Init does on the
     * PC; without this it renders its own empty defaults (a black screen).
     * Found by the host byte-order check (tests/fxcg50-bigendian). */
    VirtuaPPUMode1GbaMemory memory = { gIoMem, gVram, gBgPltt, gObjPltt, gOamMem };
    virtuappu_mode1_bind_gba_memory(&memory);
}

static inline u16 ToRgb565(u32 abgr) {
    return (u16)(((abgr & 0xF8u) << 8) | ((abgr >> 5) & 0x07E0u) | ((abgr >> 19) & 0x001Fu));
}

static int sLineSinkUsed;

/* One 240-pixel ABGR line to 336 RGB565 pixels on one or two VRAM rows. Five
 * source pixels become seven (x*5/7: s0 s0 s1 s2 s2 s3 s4); each source pixel
 * is converted once. Same result as sampling x*5/7, y*5/7 per output pixel. */
static void ScaleLine(int line, const uint32_t* row) {
    int n = sRows[line];
    if (n == 0)
        return;
    u16* dst = Fxcg_Vram() + sFirstY[line] * FXCG_SCREEN_W + OUT_X;
    u16* d = dst;
    for (int x = 0; x < MODE1_GBA_WIDTH; x += 5, row += 5, d += 7) {
        u16 c0 = ToRgb565(row[0]), c1 = ToRgb565(row[1]), c2 = ToRgb565(row[2]);
        u16 c3 = ToRgb565(row[3]), c4 = ToRgb565(row[4]);
        d[0] = c0;
        d[1] = c0;
        d[2] = c1;
        d[3] = c2;
        d[4] = c2;
        d[5] = c3;
        d[6] = c4;
    }
    if (n > 1)
        memcpy(dst + FXCG_SCREEN_W, dst, OUT_W * sizeof(u16));
}

static void ScaleLineSink(int line, const uint32_t* row) {
    sLineSinkUsed = 1;
    ScaleLine(line, row);
}

static void Present(void) {
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_FrameBegin();
#endif
    /* Through the PPU's reader: I/O is host-order halfwords on TMC_BE. */
    u16 dispcnt = virtuappu_mode1_io_read16(0x00);
    virtuappu_registers.frame_width = MODE1_GBA_WIDTH;
    virtuappu_registers.frame_pitch = MODE1_GBA_WIDTH;
    /* Same routing as Port_PPU_PresentFrame: GBA mode 0 -> VPPU mode 1
     * (text BGs), GBA modes 1 and 2 -> VPPU mode 2 (affine BG2). */
    virtuappu_registers.mode = ((dispcnt & 7) == 1 || (dispcnt & 7) == 2) ? 2 : 1;
    virtuappu_mode1_pre_line_callback = port_hdma_has_active_channels() ? port_hdma_step_line : NULL;
    virtuappu_mode1_bg2x_hdma_strobe = port_hdma_dest_overlaps(gIoMem + 0x28, gIoMem + 0x2C) != 0;
    virtuappu_mode1_bg2y_hdma_strobe = port_hdma_dest_overlaps(gIoMem + 0x2C, gIoMem + 0x30) != 0;
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_PpuBegin();
#endif
    /* Each finished line is converted and scaled straight into VRAM
     * (ScaleLine), so the PPU time below includes the scaler. */
    sLineSinkUsed = 0;
    virtuappu_mode1_line_sink = ScaleLineSink;
    virtuappu_render_frame();
    virtuappu_mode1_line_sink = NULL;
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_PpuEnd();
    FxcgPpuBench_ScaleBegin();
#endif

    if (!sLineSinkUsed) {
        /* The PPU kept the frame in virtuappu_frame_buffer (wider than 240
         * pixels): scale it here. */
        for (int line = 0; line < MODE1_GBA_HEIGHT; line++)
            ScaleLine(line, virtuappu_frame_buffer + line * MODE1_GBA_WIDTH);
    }
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_ScaleEnd();
    FxcgPpuBench_DrawOverlay();
    FxcgPpuBench_LcdBegin();
#endif
    Fxcg_Update();
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_LcdEnd();
    FxcgPpuBench_FrameEnd();
#endif
}

#ifdef TMC_FXCG_BOOTLOG
/* 60 Hz ticks spent in Present (PPU, scaler, LCD): the rest of a frame's
 * ticks is game logic and the wait. */
static unsigned sDrawTicks;
#endif

/* The game calls this once per frame. */
void VBlankIntrWait(void) {
    /* Save blocks written outside a save transaction reach the file here,
     * once per frame, not once per block (port_save.c). */
    extern void Port_Save_FrameTick(void);
    Port_Save_FrameTick();
#ifdef TMC_FXCG_BOOTLOG
    {
        static unsigned sFrames;
        sFrames++;
        FXCG_CRUMB(FXCG_STEP_GAME, sFrames);
        FXCG_CRUMBS->frames = sFrames;
        /* Every 10 frames through the title intro (logo at ~336, PRESS
         * START at ~636), then every 100, then every 600. Lines go to the
         * crumbs' log ring, so logging costs no OS call. */
        if (sFrames <= 3 || sFrames == 60 || (sFrames >= 300 && sFrames <= 720 && sFrames % 10 == 0) ||
            (sFrames <= 3000 && sFrames % 100 == 0) || sFrames % 600 == 0) {
            /* Title-screen state and live entities (kind:id), to compare
             * with the host harness. */
            extern u8 _gMenuSharedStorage[0x40];
            char ents[112];
            int n = 0;
            ents[0] = 0;
            for (int i = 0; i < MAX_ENTITIES && n < (int)sizeof(ents) - 12; i++)
                if (gEntities[i].base.kind) {
                    Entity* e = &gEntities[i].base;
                    n += snprintf(ents + n, sizeof(ents) - n, " %u:%u/d%uf%u", e->kind, e->id,
                                  e->spriteSettings.draw, e->frameIndex);
                }
            Fxcg_BootLog("frame %u intro=%u.%u timer=%u ratio=%d count=%u ents%s", sFrames, _gMenuSharedStorage[5],
                         _gMenuSharedStorage[6], *(u16*)(_gMenuSharedStorage + 8),
                         *(int*)(_gMenuSharedStorage + 0x2c), gEntCount, ents);
#ifdef TMC_FXCG_D1_PAGER
            FxcgRomStats st;
            Fxcg_RomGetStats(&st);
            Fxcg_BootLog("frame %u ticks=%u draw=%u fetches=%u evictions=%u upcalls=%u", sFrames, Fxcg_Ticks(),
                         sDrawTicks, (unsigned)st.fetches, (unsigned)st.evictions, (unsigned)st.upcalls);
#else
            Fxcg_BootLog("frame %u ticks=%u draw=%u", sFrames, Fxcg_Ticks(), sDrawTicks);
#endif
        }
    }
#endif
    *(vu16*)(gIoMem + REG_OFFSET_KEYINPUT) = (u16)(0x03FF & ~Fxcg_ReadButtons());
    if (Fxcg_RenderFrame()) {
#ifdef TMC_FXCG_BOOTLOG
        unsigned t0 = Fxcg_Ticks();
        Present();
        sDrawTicks += Fxcg_Ticks() - t0;
#else
        Present();
#endif
    }
    port_hdma_vblank_reset();
#ifdef FXCG_PANIC_SELFTEST
    {
        static unsigned sSelfTest;
        extern void Fxcg_PanicStub(uint32_t code);
        if (++sSelfTest == 5)
            Fxcg_PanicStub(0x180); /* the emulator has no exceptions */
    }
#endif
    Fxcg_WaitVBlank();
    VBlankIntr();
}

/* The game's BSS lives in sysram (port/fxcg/fxcg.ld), which gint does not
 * clear at start-up. */
extern char rxbss[], sxbss[];

#ifdef TMC_FXCG_BOOTLOG
/* Log what the previous run's breadcrumbs say it was doing (fxcg_crumbs.h),
 * then re-arm them. Only P2 accesses, before anything else runs. */
static void DumpCrumbs(void) {
    volatile FxcgCrumbs* c = FXCG_CRUMBS;
    /* A restart that briefly drops DRAM power can flip a few bits (seen on
     * hardware: 43124D42 for 43524D42), so a near miss is still dumped. */
    unsigned flipped = (unsigned)__builtin_popcount(c->magic ^ FXCG_CRUMBS_MAGIC);
    if (flipped > 6) {
        Fxcg_BootLog("crumbs: none from a previous run (magic %08X)", (unsigned)c->magic);
    } else {
        if (flipped)
            Fxcg_BootLog("crumbs: magic %08X has %u flipped bits; values below may too", (unsigned)c->magic, flipped);
        static const char* const kStep[] = { "?", "boot", "pin-page", "pak-seek", "pak-read", "pak-done",
                                             "inflate", "inflate-done", "log-write", "log-done", "pinned-all",
                                             "load-rom", "game", "os-call", "fault", "os-returned" };
        uint32_t st = c->step < sizeof(kStep) / sizeof(kStep[0]) ? c->step : 0;
        Fxcg_BootLog("crumbs: previous run step=%u(%s) arg=%08X pinned=%u pakreads=%u frames=%u tlbmisses=%u",
                     (unsigned)c->step, kStep[st], (unsigned)c->arg, (unsigned)c->pinned, (unsigned)c->ioCount,
                     (unsigned)c->frames, (unsigned)c->tlbCount);
        uint32_t n = c->tlbCount < FXCG_CRUMBS_RING ? c->tlbCount : FXCG_CRUMBS_RING;
        for (uint32_t i = n; i > 0; i--) { /* oldest first */
            uint32_t slot = (c->tlbCount - i + 1) & (FXCG_CRUMBS_RING - 1);
            Fxcg_BootLog("crumbs: miss -%u tea=%08X spc=%08X", (unsigned)(i - 1), (unsigned)c->ring[slot][0],
                         (unsigned)c->ring[slot][1]);
        }
    }
    if (flipped <= 6 && c->logMagic == FXCG_LOG_MAGIC && c->logBytes) {
        /* The previous run's in-game lines, oldest first. */
        uint32_t total = c->logBytes, start = total > FXCG_LOG_RING ? total - FXCG_LOG_RING : 0;
        Fxcg_BootLog("crumbs: previous run's in-game log (%u bytes%s):", (unsigned)total,
                     start ? ", oldest lost" : "");
        char buf[512];
        uint32_t pos = start;
        if (start) /* drop the cut first line */
            while (pos < total && c->log[pos % FXCG_LOG_RING] != '\n')
                pos++;
        while (pos < total) {
            int k = 0;
            while (k < (int)sizeof(buf) && pos < total)
                buf[k++] = c->log[pos++ % FXCG_LOG_RING];
            Fxcg_BootLogRaw(buf, k);
        }
        Fxcg_BootLog("crumbs: end of previous run's log");
    }
    if (c->panicMagic == FXCG_PANIC_MAGIC) {
        /* fxcg_panic.S: the previous run crashed with an exception. */
        Fxcg_BootLog("crumbs: CRASH code=%03X pc=%08X tea=%08X pr=%08X r15=%08X", (unsigned)c->panicCode,
                     (unsigned)c->panicSpc, (unsigned)c->panicTea, (unsigned)c->panicPr, (unsigned)c->panicR15);
        for (unsigned i = 0; i < FXCG_PANIC_STACK; i += 8)
            Fxcg_BootLog("crumbs: stack+%02X %08X %08X %08X %08X %08X %08X %08X %08X", i * 4,
                         (unsigned)c->panicStack[i], (unsigned)c->panicStack[i + 1], (unsigned)c->panicStack[i + 2],
                         (unsigned)c->panicStack[i + 3], (unsigned)c->panicStack[i + 4],
                         (unsigned)c->panicStack[i + 5], (unsigned)c->panicStack[i + 6],
                         (unsigned)c->panicStack[i + 7]);
    }
    c->panicMagic = 0;
    for (unsigned i = 0; i < offsetof(FxcgCrumbs, log) / 4; i++)
        ((volatile uint32_t*)c)[i] = 0;
    c->magic = FXCG_CRUMBS_MAGIC;
    FXCG_CRUMB(FXCG_STEP_BOOT, 0);
}
#endif

#if defined(TMC_FXCG_BOOTLOG) && !defined(FXCG_ROM_HOST)
#define FXCG_PANIC_RECORDER 1
#include <gint/exc.h>
/* fxcg_panic.S records the crash, then continues here for gint's screen. */
extern GNORETURN void Fxcg_PanicStub(uint32_t code);
GNORETURN void Fxcg_PanicTail(uint32_t code);
GNORETURN void Fxcg_PanicTail(uint32_t code) {
    gint_panic_set(NULL);
    gint_panic(code);
    for (;;) {
    }
}
#endif

int Fxcg_GameMain(void) {
    Fxcg_BootLog("== PICORI BOOT LOG ==");
#ifdef TMC_FXCG_BOOTLOG
    DumpCrumbs();
#endif
#ifdef FXCG_PANIC_RECORDER
    gint_panic_set(Fxcg_PanicStub);
#endif
    memset(rxbss, 0, (size_t)sxbss);
    Fxcg_BootLog("bss cleared (%u bytes at %08X)", (unsigned)(size_t)sxbss, (unsigned)(uintptr_t)rxbss);
    InitScaler();
    Fxcg_BootLog("scaler ready");
    if (!Fxcg_RomInit()) {
        Fxcg_BootLog("ROM init FAILED: %s", Fxcg_RomError());
        Fxcg_ShowMessage("Picori: cannot open the ROM pages.", Fxcg_RomError());
        return 1;
    }
    Fxcg_BootLog("ROM window ready");
    FXCG_CRUMB(FXCG_STEP_LOAD_ROM, 0);
    Port_LoadRom(NULL);
    Fxcg_BootLog("Port_LoadRom done");
#ifdef TMC_FXCG_PPU_BENCH
    /* Reserve libprof's TMU before the VBlank timer requests one. */
    FxcgPpuBench_Init();
#endif
    Fxcg_StartVBlank();
    Fxcg_BootLog("timer started, entering AgbMain; later lines go to the crumbs ring (next start's log)");
    Fxcg_BootLogToRing(true);
    AgbMain();
#ifdef TMC_FXCG_PPU_BENCH
    FxcgPpuBench_Quit();
#endif
    return 0;
}
