/* Run OS file-system calls in the OS world.
 *
 * gint 2.11 forwards open/read/lseek/fopen/fwrite... straight to the OS's
 * BFile syscalls from the gint world, but <gint/bfile.h> says BFile cannot
 * be used from within gint: call it under gint_world_switch(). On the
 * fx-CG50, calling it from the gint world reset the calculator at random
 * points (PICORI.LOG breadcrumbs: inside a log write, before the pak was
 * even open). Every storage access in the calculator build goes through
 * Fxcg_OsCall. */
#ifndef FXCG_OS_H
#define FXCG_OS_H

#include <stdbool.h>

/* Calls fn(arg) in the OS world and returns its result. Nested calls (fn
 * calling Fxcg_OsCall again) run directly. Not for interrupt context. */
int Fxcg_OsCall(int (*fn)(void*), void* arg);
bool Fxcg_InOsWorld(void);

#endif
