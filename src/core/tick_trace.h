/* Worker-owned counters. The core needs no SDK timer or C runtime.
 * Host programs may opt in at compile time. Keep the callback disarmed
 * outside a traced capture, including boot, prefill and silent fallback. */
#pragma once
#ifndef BL_CORE_TIMING
#if defined(XBOX) || defined(_XBOX)
#define BL_CORE_TIMING 1
#else
#define BL_CORE_TIMING 0
#endif
#endif

typedef struct BLCoreTrace {
    unsigned (*now)(void);
    unsigned detailed, soundMs, mixMs, snapshotMs, cycles, samples;
} BLCoreTrace;

#if BL_CORE_TIMING
#ifdef __cplusplus
extern "C" {
#endif
extern BLCoreTrace *bl_trace;
#ifdef __cplusplus
}
#endif
#endif
