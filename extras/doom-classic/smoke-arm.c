/* SPDX-License-Identifier: GPL-2.0-only */
/* Linux ARM test harness for QEMU. The device-independent game has no syscalls. */
#include "game.h"

extern const unsigned char test_wad[];
static _Alignas(16) unsigned char arena[GAME_ARENA32_BYTES];
static unsigned char before[GAME_WIDTH * GAME_HEIGHT * 3];
static _Alignas(16) unsigned char private_stack[128 * 1024];
extern unsigned game_call(void *stack_top, void *state,
                          unsigned (*entry)(void *), void *arg);
static unsigned on_private_stack(void *arg)
{
    unsigned sp, base;
    volatile unsigned stack_local = (unsigned)arg;
    __asm__ volatile("mov %0, sp\n mov %1, r9" : "=&r"(sp), "=&r"(base));
    return stack_local == (unsigned)arena && base == (unsigned)arena &&
           sp >= (unsigned)private_stack && sp < (unsigned)(private_stack + sizeof private_stack);
}

static _Noreturn void finish(int code)
{
    register int r0 __asm__("r0") = code;
    register int r7 __asm__("r7") = 1;
    __asm__ volatile("svc 0" : : "r"(r0), "r"(r7) : "memory");
    __builtin_unreachable();
}
static void write_bytes(const void *data, unsigned size)
{
    const unsigned char *p = data;
    while (size) {
        register int r0 __asm__("r0") = 1;
        register const void *r1 __asm__("r1") = p;
        register unsigned r2 __asm__("r2") = size;
        register int r7 __asm__("r7") = 4;
        __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
        if (r0 <= 0 || (unsigned)r0 > size) finish(8);
        p += r0;
        size -= (unsigned)r0;
    }
}
static void step(unsigned n)
{
    while (n--) if (!game_tick()) finish(2);
}

_Noreturn void _start(void)
{
    if (!game_call(private_stack + sizeof private_stack, arena, on_private_stack, arena)) finish(9);
    if (!game_start(arena, sizeof arena, test_wad, GAME_WAD_BYTES)) finish(1);
    step(80);
    const unsigned char *frame = game_frame();
    if (!frame || game_ammo() != 50) finish(3);
    for (unsigned i = 0; i < sizeof before; ++i) before[i] = frame[i];
    game_key(GAME_UP, 1);
    step(12);
    game_key(GAME_UP, 0);
    step(1);
    frame = game_frame();
    unsigned i = 0;
    while (i < sizeof before && frame[i] == before[i]) ++i;
    if (i == sizeof before) finish(4);
    game_key(GAME_FIRE, 1);
    step(30);
    game_release_keys();
    step(1);
    if (game_ammo() >= 50 || game_arena_used() > sizeof arena) finish(5);
    static const char header[] = "P6\n320 200\n255\n";
    write_bytes(header, sizeof header - 1);
    write_bytes(game_frame(), sizeof before);
    finish(0);
}
