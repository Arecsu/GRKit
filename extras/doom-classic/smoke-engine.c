/* SPDX-License-Identifier: GPL-2.0-only */
/* Run the same packed engine twice, at distinct writable-state addresses. */
#include "engine-session.h"
#include "fullscreen.h"

extern const unsigned char test_wad[];
static _Alignas(16) unsigned char session[2][DOOM_SESSION_BYTES];
static unsigned lcd[DOOM_LCD_WIDTH * DOOM_LCD_HEIGHT];

static _Noreturn void finish(int code)
{
    register int r0 __asm__("r0") = code;
    register int r7 __asm__("r7") = 1;
    __asm__ volatile("svc 0" : : "r"(r0), "r"(r7) : "memory");
    __builtin_unreachable();
}

static unsigned frame_hash(void)
{
    unsigned h = 2166136261u;
    for (unsigned i = 0; i < sizeof lcd / sizeof *lcd; ++i) h = (h ^ lcd[i]) * 16777619u;
    return h;
}

static unsigned long call(void *p, enum game_command command, enum game_action action, int down)
{
    struct game_request req = {command, (unsigned char *)p + DOOM_ENGINE_STATE_BYTES, test_wad, action, down};
    return doom_call(p, &req);
}

static unsigned long command(void *p, enum game_command cmd) { return call(p, cmd, GAME_UP, 0); }

static unsigned snapshot(void *p)
{
    const unsigned char *rgb = (const unsigned char *)command(p, GAME_FRAME);
    if (!rgb) finish(4);
    doom_fullscreen(lcd, DOOM_LCD_WIDTH, rgb, 0);
    return frame_hash();
}

static void step(void *p, unsigned n)
{
    while (n--) if (!command(p, GAME_TICK)) finish(3);
}

static unsigned audio_peak(void *p, int mask, unsigned chunks)
{
    unsigned peak = 0;
    while (chunks--) {
        const short *samples = (const short *)call(p, GAME_AUDIO, GAME_UP, mask);
        if (!samples) finish(8);
        for (unsigned i = 0; i < 2u * GAME_AUDIO_FRAMES; ++i) {
            int s = samples[i];
            unsigned a = (unsigned)(s < 0 ? -s : s);
            if (a > peak) peak = a;
        }
    }
    return peak;
}

_Noreturn void _start(void)
{
    unsigned hashes[2];
    for (unsigned i = 0; i < 2; ++i) {
        void *p = session[i];
        doom_prepare_state(p);
        if (!command(p, GAME_START)) finish(1);
        step(p, 80);
        if (command(p, GAME_AMMO) != 50) finish(2);
        hashes[i] = snapshot(p);
        if (audio_peak(p, 0, 1) != 0 || audio_peak(p, 2, 16) < 100u) finish(9);
        call(p, GAME_KEY, GAME_UP, 1);
        step(p, 12);
        call(p, GAME_KEY, GAME_UP, 0);
        if (snapshot(p) == hashes[i]) finish(5);
        call(p, GAME_KEY, GAME_FIRE, 1);
        step(p, 30);
        call(p, GAME_KEY, GAME_FIRE, 0);
        if (command(p, GAME_AMMO) >= 50 || audio_peak(p, 1, 8) < 100u ||
            audio_peak(p, 3, 8) < 100u) finish(6);
    }
    finish(hashes[0] == hashes[1] ? 0 : 7);
}
