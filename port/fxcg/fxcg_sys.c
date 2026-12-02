/* fx-CG50 frontend, gint side: keyboard, display, 60 Hz timer and main(). */
#include "fxcg_sys.h"

#include <gint/clock.h>
#include <gint/cpu.h>
#include <gint/display.h>
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <gint/timer.h>

/* D-pad on the arrows; A = SHIFT, B = ALPHA, L = F1, R = F2, Select = F5,
 * Start = F6 or EXE. MENU goes to the calculator's main menu and back.
 * Bits follow GBA KEYINPUT: A, B, Select, Start, Right, Left, Up, Down, R, L. */
static const struct {
    int key;
    uint16_t bit;
} sKeyMap[] = {
    { KEY_SHIFT, 1u << 0 }, { KEY_ALPHA, 1u << 1 }, { KEY_F5, 1u << 2 },   { KEY_F6, 1u << 3 },
    { KEY_EXE, 1u << 3 },   { KEY_RIGHT, 1u << 4 }, { KEY_LEFT, 1u << 5 }, { KEY_UP, 1u << 6 },
    { KEY_DOWN, 1u << 7 },  { KEY_F2, 1u << 8 },    { KEY_F1, 1u << 9 },
};

uint16_t Fxcg_ReadButtons(void) {
    uint16_t held = 0;
    clearevents();
    if (keydown(KEY_MENU))
        gint_osmenu();
    for (unsigned i = 0; i < sizeof(sKeyMap) / sizeof(sKeyMap[0]); i++) {
        if (keydown(sKeyMap[i].key))
            held |= sKeyMap[i].bit;
    }
    return held;
}

uint16_t* Fxcg_Vram(void) {
    return gint_vram;
}

void Fxcg_Update(void) {
    dupdate();
}

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef TMC_FXCG_BOOTLOG
static char sBootLogBuffer[2048];
static size_t sBootLogUsed;
static bool sBootLogStarted;
static bool sBootLogDropped;

void Fxcg_BootLogStart(void) {
    sBootLogUsed = 0;
    sBootLogDropped = false;
    int fd = open("/PICORI.LOG", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    sBootLogStarted = fd >= 0;
    if (fd >= 0)
        close(fd);
}

void Fxcg_BootLog(const char* fmt, ...) {
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof(line) - 2)
        n = (int)sizeof(line) - 2;
    line[n++] = '\n';
    if (sBootLogUsed + (size_t)n > sizeof(sBootLogBuffer)) {
        sBootLogDropped = true;
        return;
    }
    memcpy(sBootLogBuffer + sBootLogUsed, line, (size_t)n);
    sBootLogUsed += (size_t)n;
}

void Fxcg_BootLogFlush(void) {
    if (!sBootLogStarted || !sBootLogUsed)
        return;
    if (sBootLogDropped && sBootLogUsed + sizeof("[boot log truncated]\n") - 1 <= sizeof(sBootLogBuffer)) {
        static const char marker[] = "[boot log truncated]\n";
        memcpy(sBootLogBuffer + sBootLogUsed, marker, sizeof(marker) - 1);
        sBootLogUsed += sizeof(marker) - 1;
        sBootLogDropped = false;
    }
    int fd = open("/PICORI.LOG", O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return;
    size_t done = 0;
    while (done < sBootLogUsed) {
        ssize_t n = write(fd, sBootLogBuffer + done, sBootLogUsed - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        done += (size_t)n;
    }
    close(fd);
    if (done) {
        sBootLogUsed -= done;
        if (sBootLogUsed)
            memmove(sBootLogBuffer, sBootLogBuffer + done, sBootLogUsed);
    }
}
#else
void Fxcg_BootLogStart(void) {}
void Fxcg_BootLog(const char* fmt, ...) {
    (void)fmt;
}
void Fxcg_BootLogFlush(void) {}
#endif

bool Fxcg_RenderFrame(void) {
    return true;
}

void Fxcg_Clear(void) {
    dclear(C_BLACK);
}

void Fxcg_ShowMessage(const char* line1, const char* line2) {
    dclear(C_BLACK);
    dtext(4, 4, C_WHITE, line1);
    if (line2)
        dtext(4, 20, C_WHITE, line2);
#ifdef TMC_FXCG_EMULATOR_TEST
    /* Reserved framebuffer sentinel: the headless emulator oracle
     * verifies that this fail-closed message path was reached. */
    Fxcg_Vram()[0] = 0x07e0;
#endif
    dupdate();
#ifdef TMC_FXCG_EMULATOR_TEST
    /* Hold the rendered screen; the emulator has no physical key. */
    for (;;) __asm__ volatile("nop");
#else
    getkey();
#endif
}

static volatile int sTicks;
static int sLastTick;

static int Fxcg_Tick(void) {
    sTicks++;
    return TIMER_CONTINUE;
}

void Fxcg_StartVBlank(void) {
    int t = timer_configure(TIMER_ANY, 16667, GINT_CALL(Fxcg_Tick));
    if (t >= 0)
        timer_start(t);
}

/* Frames that run long are not made up: the game runs slower, as a GBA does
 * under lag. */
void Fxcg_WaitVBlank(void) {
    while (sTicks == sLastTick)
        sleep();
    sLastTick = sTicks;
}

int main(void) {
    return Fxcg_GameMain();
}
