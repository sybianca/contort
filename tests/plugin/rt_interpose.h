// SPDX-License-Identifier: AGPL-3.0-only
// macOS only: counts what the armed thread asks of the C allocator and of the system locks, whichever
// library the call comes from (adapted from Confine).
#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

// Starts counting, from zero, for the calling thread.
void contortRtArm (void);
void contortRtDisarm (void);
// malloc, calloc, realloc, free and aligned allocations.
int contortRtHeapCalls (void);
// Mutexes, read-write locks and unfair locks, the try variants included.
int contortRtLockCalls (void);

#ifdef __cplusplus
}
#endif
