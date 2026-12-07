#include "fxcg_os.h"
#include "fxcg_crumbs.h"

#include <gint/gint.h>

static int sDepth;

int Fxcg_OsCall(int (*fn)(void*), void* arg) {
    if (sDepth)
        return fn(arg);
#ifdef TMC_FXCG_BOOTLOG
    uint32_t step = FXCG_CRUMBS->step, stepArg = FXCG_CRUMBS->arg;
#endif
    FXCG_CRUMB(FXCG_STEP_OS_CALL, (uintptr_t)fn);
    sDepth++;
    int rc = gint_world_switch(GINT_CALL(fn, arg));
    sDepth--;
#ifdef TMC_FXCG_BOOTLOG
    FXCG_CRUMB(step, stepArg);
#endif
    return rc;
}

bool Fxcg_InOsWorld(void) {
    return sDepth != 0;
}
