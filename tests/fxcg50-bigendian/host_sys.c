/* Host stand-in for port/fxcg/fxcg_sys.c (gint) and fxcg_rom.c, so the
 * calculator configuration of the game (TMC_EMBEDDED, TMC_ROM_WINDOW, and
 * TMC_BE on big-endian hosts) runs as a Linux program. Built twice by
 * run_compare.sh: big-endian PowerPC under qemu-ppc and little-endian
 * 32-bit x86. Only byte order differs, so frames that differ point at
 * byte-order bugs in code the calculator runs.
 *
 * usage: picori-host <baserom.gba> <frames> [input-script] [ppm-every]
 *   input-script: "tick:button[:hold],..." as TMC_TEST_INPUT
 *                 (a b select start right left up down r l)
 * Prints "FRAME n hash" (FNV-1a of the 396x224 RGB565 screen) per frame. */
#include "fxcg_rom.h"
#include "fxcg_sys.h"
#include "fxcg_crumbs.h"

#include <fcntl.h>
#include <stdarg.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define WINDOW 0x20000000u

extern unsigned char* gRomData;
extern unsigned int gRomSize;

#ifdef TMC_FXCG_BOOTLOG
FxcgCrumbs gFxcgHostCrumbs; /* fxcg_crumbs.h, with HOST_CFLAGS=-DTMC_FXCG_BOOTLOG=1 */
#endif

static uint16_t sVram[FXCG_SCREEN_W * FXCG_SCREEN_H];
static unsigned sFrame, sFrames, sPpmEvery;
static unsigned sPakFaults;
static int sTouchFd = -1, sRomFd = -1;
static const char* sRomPath;

static struct {
    unsigned tick, until;
    uint16_t bit;
} sInput[2048];
static int sInputCount;

static void ParseInput(const char* script) {
    static const char* names[] = { "a", "b", "select", "start", "right", "left", "up", "down", "r", "l" };
    static char buf[65536];
    snprintf(buf, sizeof(buf), "%s", script);
    for (char* tok = strtok(buf, ","); tok && sInputCount < 2048; tok = strtok(NULL, ",")) {
        unsigned tick = 0, hold = 1;
        char name[16] = "";
        if (sscanf(tok, "%u:%15[a-z]:%u", &tick, name, &hold) < 2)
            continue;
        for (int b = 0; b < 10; b++)
            if (strcmp(name, names[b]) == 0) {
                sInput[sInputCount].tick = tick;
                sInput[sInputCount].until = tick + (hold ? hold : 1);
                sInput[sInputCount].bit = (uint16_t)(1u << b);
                sInputCount++;
            }
    }
}

uint16_t Fxcg_ReadButtons(void) {
    uint16_t held = 0;
    for (int i = 0; i < sInputCount; i++)
        if (sFrame >= sInput[i].tick && sFrame < sInput[i].until)
            held |= sInput[i].bit;
    return held;
}

/* HOST_RENDER_FROM=n: skip drawing before frame n (much faster replays for
 * a dump at frame n; the frame hashes before n are then meaningless). */
bool Fxcg_RenderFrame(void) {
    static long sFrom = -2;
    if (sFrom == -2) {
        const char* e = getenv("HOST_RENDER_FROM");
        sFrom = e ? strtol(e, NULL, 0) : 0;
    }
    return (long)sFrame >= sFrom;
}

void Fxcg_BootLogRaw(const char* text, int len) {
    fwrite(text, 1, (size_t)len, stderr);
}

void Fxcg_BootLogToRing(bool on) {
    (void)on; /* the host has no resets to survive */
}

unsigned Fxcg_Ticks(void) {
    return sFrame;
}

/* The calculator's boot log goes to stderr here. */
void Fxcg_BootLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[bootlog] ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

uint16_t* Fxcg_Vram(void) {
    return sVram;
}

static void SavePpm(void) {
    char name[64];
    snprintf(name, sizeof(name), "frame-%05u.ppm", sFrame);
    FILE* f = fopen(name, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", FXCG_SCREEN_W, FXCG_SCREEN_H);
    for (int i = 0; i < FXCG_SCREEN_W * FXCG_SCREEN_H; i++) {
        uint16_t p = sVram[i];
        unsigned char rgb[3] = { (unsigned char)((p >> 11) << 3), (unsigned char)(((p >> 5) & 63) << 2),
                                 (unsigned char)((p & 31) << 3) };
        fwrite(rgb, 3, 1, f);
    }
    fclose(f);
}

/* HOST_DUMP_FRAME=n: write the GBA memories after frame n in a byte-order
 * independent form (u16 arrays as little-endian values, I/O as halfwords,
 * VRAM as bytes), so the two builds' dumps can be compared with cmp. */
extern unsigned char gIoMem[], gVram[];
extern unsigned short gBgPltt[], gObjPltt[], gOamMem[];
static void DumpU16(FILE* f, const unsigned short* p, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        unsigned char b[2] = { (unsigned char)p[i], (unsigned char)(p[i] >> 8) };
        fwrite(b, 2, 1, f);
    }
}
/* Entity state in text, the same on both byte orders (dump-NNNNN.txt). */
#include "entity.h"
#include "player.h"
#include "map.h"
static void DumpEntity(FILE* f, const char* tag, int i, Entity* e) {
    fprintf(f, "%s%02d kind=%u id=%u type=%u type2=%u act=%u sub=%u x=%d y=%d z=%d spr=%u anim=%u fidx=%u frame=%u fss=%u "
               "offx=%d offy=%d animState=%u ptr=%ld\n",
            tag, i, e->kind, e->id, e->type, e->type2, e->action, e->subAction, e->x.HALF.HI, e->y.HALF.HI,
            e->z.HALF.HI, (unsigned)e->spriteIndex, e->animIndex, e->frameIndex, e->frame, e->frameSpriteSettings,
            e->spriteOffsetX, e->spriteOffsetY, e->animationState,
            e->animPtr ? (long)((const unsigned char*)e->animPtr - gRomData) : -1L);
}
static void DumpEntities(void) {
    char name[64];
    snprintf(name, sizeof(name), "dump-%05u.txt", sFrame);
    FILE* f = fopen(name, "w");
    if (!f)
        return;
    DumpEntity(f, "P", 0, &gPlayerEntity.base);
    {
        Entity* e = &gPlayerEntity.base;
        const Hitbox* hb = e->hitbox;
        fprintf(f, "HB layer=%u colFlags=%u colMask=%u flags=%u hb=%d,%d,%u,%u,%u,%u,%u,%u\n", e->collisionLayer,
                e->collisionFlags, e->collisionMask, e->flags, hb ? hb->offset_x : 0, hb ? hb->offset_y : 0,
                hb ? hb->unk2[0] : 0, hb ? hb->unk2[1] : 0, hb ? hb->unk2[2] : 0, hb ? hb->unk2[3] : 0,
                hb ? hb->width : 0, hb ? hb->height : 0);
        fprintf(f, "PS flags=%08x framestate=%u dir=%u held=%04x\n", (unsigned)gPlayerState.flags,
                gPlayerState.framestate, gPlayerState.direction, gPlayerState.playerInput.heldInput);
    }
    /* The room's map layers, compared by value (byte-order independent). */
    {
        extern MapLayer gMapBottom, gMapTop;
        MapLayer* layers[2] = { &gMapBottom, &gMapTop };
        for (int l = 0; l < 2; l++) {
            MapLayer* m = layers[l];
            unsigned long h[6] = { 0 };
            for (unsigned i = 0; i < sizeof(m->mapData) / 2; i++) h[0] = h[0] * 31 + m->mapData[i];
            for (unsigned i = 0; i < sizeof(m->collisionData); i++) h[1] = h[1] * 31 + m->collisionData[i];
            for (unsigned i = 0; i < sizeof(m->mapDataOriginal) / 2; i++) h[2] = h[2] * 31 + m->mapDataOriginal[i];
            for (unsigned i = 0; i < sizeof(m->tileTypes) / 2; i++) h[3] = h[3] * 31 + m->tileTypes[i];
            for (unsigned i = 0; i < sizeof(m->tileIndices) / 2; i++) h[4] = h[4] * 31 + m->tileIndices[i];
            for (unsigned i = 0; i < sizeof(m->actTiles); i++) h[5] = h[5] * 31 + m->actTiles[i];
            fprintf(f, "L%d mapData=%08lx collision=%08lx original=%08lx tileTypes=%08lx tileIndices=%08lx act=%08lx\n", l,
                    h[0] & 0xffffffffUL, h[1] & 0xffffffffUL, h[2] & 0xffffffffUL, h[3] & 0xffffffffUL,
                    h[4] & 0xffffffffUL, h[5] & 0xffffffffUL);
        }
    }
    for (int i = 0; i < MAX_ENTITIES; i++)
        if (gEntities[i].base.kind)
            DumpEntity(f, "E", i, &gEntities[i].base);
    fclose(f);
}

/* HOST_TRACE_FROM=n: one line per frame from frame n with the player's
 * movement state (trace.txt), to find where two builds' physics part. */
static void TracePlayer(void) {
    static long sFrom = -2;
    static FILE* sTrace;
    if (sFrom == -2) {
        const char* e = getenv("HOST_TRACE_FROM");
        sFrom = e ? strtol(e, NULL, 0) : -1;
    }
    if (sFrom < 0 || (long)sFrame < sFrom)
        return;
    if (!sTrace && !(sTrace = fopen("trace.txt", "w")))
        return;
    Entity* e = &gPlayerEntity.base;
    fprintf(sTrace, "%u x=%08x y=%08x z=%08x spd=%d dir=%u col=%04x act=%u sub=%u anim=%u fidx=%u\n", sFrame,
            (unsigned)e->x.WORD, (unsigned)e->y.WORD, (unsigned)e->z.WORD, e->speed, e->direction, e->collisions,
            e->action, e->subAction, e->animIndex, e->frameIndex);
    fflush(sTrace);
}

static void DumpMemories(void) {
    DumpEntities();
    char name[64];
    snprintf(name, sizeof(name), "dump-%05u.bin", sFrame);
    FILE* f = fopen(name, "wb");
    if (!f)
        return;
    DumpU16(f, gBgPltt, 256);             /* 0x00000 */
    DumpU16(f, gObjPltt, 256);            /* 0x00200 */
    DumpU16(f, gOamMem, 0x200);           /* 0x00400 */
    DumpU16(f, (const unsigned short*)gIoMem, 0x200); /* 0x00800: I/O, host-order halfwords */
    fwrite(gVram, 1, 0x18000, f);         /* 0x00C00 */
    fclose(f);
}

void Fxcg_Update(void) {
    static long sDumpFrame = -2;
    if (sDumpFrame == -2) {
        const char* e = getenv("HOST_DUMP_FRAME");
        sDumpFrame = e ? strtol(e, NULL, 0) : -1;
    }
    if ((long)sFrame == sDumpFrame)
        DumpMemories();
    TracePlayer();
    uint32_t h = 2166136261u;
    for (int i = 0; i < FXCG_SCREEN_W * FXCG_SCREEN_H; i++) {
        h = (h ^ (sVram[i] & 0xFF)) * 16777619u;
        h = (h ^ (sVram[i] >> 8)) * 16777619u;
    }
    /* OAM entries the game emitted this frame (gOAMControls.updated), read
     * from the copy CopyOAM() made in game memory: OAM slots that are not
     * the hidden placeholder 0x02A0 in attr0. */
    {
        extern unsigned short gOamMem[];
        unsigned visible = 0;
        for (int i = 0; i < 128; i++)
            visible += gOamMem[i * 4] != 0x02A0;
        printf("FRAME %u %08x oam=%u\n", sFrame, (unsigned)h, visible);
    }
    if (sPpmEvery && sFrame % sPpmEvery == 0)
        SavePpm();
}

void Fxcg_Clear(void) {
    memset(sVram, 0, sizeof(sVram));
}

void Fxcg_ShowMessage(const char* line1, const char* line2) {
    printf("MESSAGE %s / %s\n", line1, line2 ? line2 : "");
    fflush(stdout);
    exit(1);
}

void Fxcg_StartVBlank(void) {}

void Fxcg_WaitVBlank(void) {
    if (++sFrame >= sFrames) {
        printf("DONE %u pak_faults=%u\n", sFrame, sPakFaults);
        fflush(stdout);
        exit(0);
    }
}

/* The ROM window at 0x20000000, where the linker put the ROM-resident
 * symbols (rom_symbols.ld). Two modes:
 *  - default: the whole ROM file mapped read-only;
 *  - HOST_PAK=<Picori.pak>: the calculator's D1 pager simulated. The window
 *    starts unmapped; the first touch of a page faults (SIGSEGV here, a TLB
 *    miss there), the page comes from the pak through fxcg_rom.c's reader and
 *    cache (FXCG_ROM_HOST) and is entered read-only. A page the pak lacks
 *    stops the run with "MISSING_PAGE", as the calculator would.
 *  - HOST_TOUCH=<file>: the same faulting window, served from the ROM file;
 *    every page's first touch is logged as "play <page>", the format
 *    scripts/fxcg/build_page_pak.py takes with --boot=. */
static void PakFault(int sig, siginfo_t* info, void* ctx) {
    (void)sig;
    (void)ctx;
    uintptr_t a = (uintptr_t)info->si_addr;
    if (a < WINDOW || a >= WINDOW + (16u << 20)) {
        signal(SIGSEGV, SIG_DFL);
        return; /* a real crash: fault again with the default action */
    }
    uint32_t page = (uint32_t)((a - WINDOW) >> 12);
    void* va = (void*)(WINDOW + ((uintptr_t)page << 12));
    if (sTouchFd >= 0) { /* HOST_TOUCH: serve from the ROM file, log the page */
        char line[32];
        int n = snprintf(line, sizeof(line), "play %u\n", (unsigned)page);
        if (write(sTouchFd, line, (size_t)n) < 0) {}
        mprotect(va, 4096, PROT_READ | PROT_WRITE);
        if (pread(sRomFd, va, 4096, (off_t)page << 12) != 4096) {}
        mprotect(va, 4096, PROT_READ);
        sPakFaults++;
        return;
    }
    const uint8_t* frame = Fxcg_RomFetch(page, false);
    if (!frame) {
        char msg[96];
        int n = snprintf(msg, sizeof(msg), "MISSING_PAGE %u frame %u\n", (unsigned)page, sFrame);
        if (write(1, msg, (size_t)n) < 0) {}
        _exit(3);
    }
    mprotect(va, 4096, PROT_READ | PROT_WRITE);
    memcpy(va, frame, 4096);
    mprotect(va, 4096, PROT_READ);
    sPakFaults++;
}

bool Fxcg_RomInit(void) {
    const char* pak = getenv("HOST_PAK");
    const char* touch = getenv("HOST_TOUCH");
    if ((pak && *pak) || (touch && *touch)) {
        if (touch && *touch) {
            sTouchFd = open(touch, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            sRomFd = open(sRomPath, O_RDONLY);
            if (sTouchFd < 0 || sRomFd < 0)
                return false;
        } else if (!Fxcg_RomInitHost(pak, 0)) {
            return false;
        }
        void* p = mmap((void*)(uintptr_t)WINDOW, 16u << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        if (p != (void*)(uintptr_t)WINDOW)
            return false;
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = PakFault;
        sa.sa_flags = SA_SIGINFO | SA_NODEFER;
        sigaction(SIGSEGV, &sa, NULL);
        gRomData = (unsigned char*)p;
        gRomSize = 16u << 20;
        return true;
    }
    int fd = open(sRomPath, O_RDONLY);
    if (fd < 0)
        return false;
    void* p = mmap((void*)(uintptr_t)WINDOW, 16u << 20, PROT_READ, MAP_PRIVATE | MAP_FIXED, fd, 0);
    close(fd);
    if (p != (void*)(uintptr_t)WINDOW)
        return false;
    gRomData = (unsigned char*)p;
    gRomSize = 16u << 20;
    return true;
}

/* Fxcg_RomError() comes from fxcg_rom.c. */

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <baserom.gba> <frames> [input-script] [ppm-every]\n", argv[0]);
        return 2;
    }
    sRomPath = argv[1];
    sFrames = (unsigned)strtoul(argv[2], NULL, 0);
    if (argc > 3)
        ParseInput(argv[3]);
    if (argc > 4)
        sPpmEvery = (unsigned)strtoul(argv[4], NULL, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);
    return Fxcg_GameMain();
}

/* Fxcg_GameMain() clears the calculator's sysram BSS (fxcg.ld). On the host
 * that BSS is ordinary BSS, already zero: clear a dummy instead. The linker
 * defines sxbss = 0 (run_compare.sh). */
char rxbss[16];
