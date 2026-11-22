/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GRKIT_DOOM_ENGINE_SESSION_H
#define GRKIT_DOOM_ENGINE_SESSION_H
#include "game.h"
#include "engine-layout.h"

#define DOOM_STACK_BYTES (128u * 1024u)
#define DOOM_SESSION_BYTES (DOOM_ENGINE_STATE_BYTES + GAME_ARENA32_BYTES + DOOM_STACK_BYTES)
#define DOOM_DATA_LINK 0x10000000u

extern const unsigned char doom_engine_code[], doom_engine_template[];
extern const unsigned doom_engine_fixups[];

static inline void doom_prepare_state(void *memory)
{
    unsigned char *data = memory;
    for (unsigned i = 0; i < DOOM_ENGINE_DATA_BYTES; ++i) data[i] = doom_engine_template[i];
    for (unsigned i = DOOM_ENGINE_DATA_BYTES; i < DOOM_ENGINE_STATE_BYTES; ++i) data[i] = 0;
    for (unsigned i = 0; i < DOOM_ENGINE_FIXUPS; ++i) {
        unsigned char *p = data + doom_engine_fixups[i];
        unsigned value = p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
        unsigned resolved = value >= DOOM_DATA_LINK ? (unsigned long)data + value - DOOM_DATA_LINK :
                            (unsigned long)doom_engine_code + value;
        for (unsigned j = 0; j < 4; ++j) p[j] = (unsigned char)(resolved >> (j * 8));
    }
}

static inline unsigned long doom_call(void *memory, struct game_request *req)
{
    typedef unsigned long (*dispatch)(void *);
    typedef unsigned long (*trampoline)(void *, void *, dispatch, void *);
    trampoline call = (trampoline)(unsigned long)(doom_engine_code + DOOM_ENGINE_GAME_CALL);
    dispatch target = (dispatch)(unsigned long)(doom_engine_code + DOOM_ENGINE_GAME_DISPATCH);
    return call((unsigned char *)memory + DOOM_SESSION_BYTES, memory, target, req);
}
#endif
