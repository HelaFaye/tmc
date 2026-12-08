#include "fxcg_os.h"
#include "fxcg_crumbs.h"

#include <gint/gint.h>
#include <gint/kmalloc.h>
#include <stdint.h>

/* OS calls run on their own stack. gint's stack on the fx-CG50 is 16 KiB,
 * and the OS's file system needs more than 12 KiB of it on top of whatever
 * the game has used: the save loader (8 KiB local) hit gint's panic 0x1080,
 * "Stack overflow during world switch", on hardware. 48 KiB from add-in
 * RAM, allocated once. gint's canary at the bottom of its own stack is
 * never reached from here. */
#define OS_STACK_SIZE (48 * 1024)

#ifdef TMC_FXCG_BOOTLOG
/* Weak: the probes link this file without the boot log. */
extern void Fxcg_BootLog(const char* fmt, ...) __attribute__((weak));
extern bool Fxcg_BootLogRingOn(void) __attribute__((weak));
/* During play the boot log goes to the crumbs ring (no OS call), so each OS
 * call made during play, a game save for one, is recorded there. */
#define RING_LOG(...) \
    ((Fxcg_BootLogRingOn && Fxcg_BootLog && Fxcg_BootLogRingOn()) ? Fxcg_BootLog(__VA_ARGS__) : (void)0)
#else
#define RING_LOG(...) ((void)0)
#endif

static int sDepth;
static uint8_t* sStack;
static int (*sFn)(void*);
static void* sArg;

/* int Fxcg_CallOnStack(int (*fn)(void*), void* arg, void* stackTop):
 * calls fn(arg) with r15 = stackTop, then restores r15. */
int Fxcg_CallOnStack(int (*fn)(void*), void* arg, void* stackTop);
__asm__(".section .text\n"
        "	.align 2\n"
        "	.global _Fxcg_CallOnStack\n"
        "_Fxcg_CallOnStack:\n"
        "	mov.l	r14, @-r15\n"
        "	sts.l	pr, @-r15\n"
        "	mov	r15, r14\n" /* r14: the caller's stack (callee-saved) */
        "	mov	r6, r15\n"
        "	jsr	@r4\n"
        "	mov	r5, r4\n"
        "	mov	r14, r15\n"
        "	lds.l	@r15+, pr\n"
        "	rts\n"
        "	mov.l	@r15+, r14\n");

static int SwitchOnOsStack(void* unused) {
    (void)unused;
    return gint_world_switch(GINT_CALL(sFn, sArg));
}

int Fxcg_OsCall(int (*fn)(void*), void* arg) {
    if (sDepth)
        return fn(arg);
    if (!sStack)
        sStack = kmalloc(OS_STACK_SIZE, "_uram");
#ifdef TMC_FXCG_BOOTLOG
    uint32_t step = FXCG_CRUMBS->step, stepArg = FXCG_CRUMBS->arg;
#endif
    RING_LOG("os-call %08X", (unsigned)(uintptr_t)fn);
    FXCG_CRUMB(FXCG_STEP_OS_CALL, (uintptr_t)fn);
    sDepth++;
    sFn = fn;
    sArg = arg;
    int rc = sStack ? Fxcg_CallOnStack(SwitchOnOsStack, NULL, sStack + OS_STACK_SIZE)
                    : gint_world_switch(GINT_CALL(fn, arg));
    sDepth--;
#ifdef TMC_FXCG_BOOTLOG
    FXCG_CRUMB(FXCG_STEP_OS_RETURNED, (uintptr_t)fn);
    RING_LOG("os-call %08X returned %d", (unsigned)(uintptr_t)fn, rc);
    FXCG_CRUMB(step, stepArg);
#endif
    return rc;
}

bool Fxcg_InOsWorld(void) {
    return sDepth != 0;
}
