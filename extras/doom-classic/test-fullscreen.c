/* SPDX-License-Identifier: GPL-2.0-only */
#include "fullscreen.h"
#include <assert.h>

#define STRIDE 736u
#define SENTINEL 0x12345678u
static unsigned lcd[1 + DOOM_LCD_HEIGHT * STRIDE + 1];
static unsigned char rgb[GAME_WIDTH * GAME_HEIGHT * 3u];

int main(void)
{
    for (unsigned i = 0; i < sizeof lcd / sizeof lcd[0]; ++i) lcd[i] = SENTINEL;
    rgb[0] = 1;
    rgb[1] = 2;
    rgb[2] = 3;
    rgb[sizeof rgb - 1] = 0x80;
    unsigned *out = lcd + 1;
    doom_fullscreen(out, STRIDE, rgb, 0);
    assert(out[0] == 0xff000000u && out[39] == 0xff000000u);
    assert(out[40] == 0xff030201u && out[41] == 0xff030201u);
    const unsigned last = (DOOM_LCD_HEIGHT - 1) * STRIDE;
    assert(out[last + 678] == 0xff800000u && out[last + 679] == 0xff800000u);
    assert(out[last + 680] == 0xff000000u && out[last + 719] == 0xff000000u);
    doom_fullscreen(out, STRIDE, 0, 0xff282828u);
    for (unsigned y = 0; y < DOOM_LCD_HEIGHT; ++y) {
        for (unsigned x = 0; x < DOOM_LCD_WIDTH; ++x) assert(out[y * STRIDE + x] == 0xff282828u);
        for (unsigned x = DOOM_LCD_WIDTH; x < STRIDE; ++x) assert(out[y * STRIDE + x] == SENTINEL);
    }
    assert(lcd[0] == SENTINEL && out[DOOM_LCD_HEIGHT * STRIDE] == SENTINEL);
    doom_fullscreen(out, DOOM_LCD_WIDTH - 1, rgb, 0);
    assert(out[40] == 0xff282828u);
}
