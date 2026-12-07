#include "fxcg_os.h"

#include <gint/gint.h>

static int sDepth;

int Fxcg_OsCall(int (*fn)(void*), void* arg) {
    if (sDepth)
        return fn(arg);
    sDepth++;
    int rc = gint_world_switch(GINT_CALL(fn, arg));
    sDepth--;
    return rc;
}

bool Fxcg_InOsWorld(void) {
    return sDepth != 0;
}
