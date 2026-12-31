/* One description per module serves both directions, so that saving and loading
 * can't disagree. Everything is little-endian, as on the Xbox. */
#pragma once
#include "rx_types.h"
typedef struct {
    unsigned char *p;
    unsigned at, limit;
    int load, bad;
} State;
static inline void state_bytes(State *s, void *v, unsigned n)
{
    if (s->bad || n > s->limit - s->at) { s->bad = 1; return; }
    if (s->load) memcpy(v, s->p + s->at, n);
    else memcpy(s->p + s->at, v, n);
    s->at += n;
}
#define STATE(s, v) state_bytes((s), &(v), sizeof(v))
#ifdef __cplusplus
extern "C" {
#endif
void cpu_state(State *s);
void gen_state(State *s);
void snd_state(State *s);
void ym_state(State *s);
#ifdef __cplusplus
}
#endif
