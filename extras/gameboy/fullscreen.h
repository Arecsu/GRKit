/* SPDX-License-Identifier: MIT */
#ifndef GRKIT_GAMEBOY_FULLSCREEN_H
#define GRKIT_GAMEBOY_FULLSCREEN_H

#define GAMEBOY_LCD_WIDTH 720u
#define GAMEBOY_LCD_HEIGHT 480u
#define GAMEBOY_SCALE 3u
#define GAMEBOY_LEFT ((GAMEBOY_LCD_WIDTH - GAMEBOY_SCALE * LCD_WIDTH) / 2u)
#define GAMEBOY_TOP ((GAMEBOY_LCD_HEIGHT - GAMEBOY_SCALE * LCD_HEIGHT) / 2u)
#define GAMEBOY_LOADING_COLOR 0xff181818u
#define GAMEBOY_FAILED_COLOR 0xff2020b0u

/* The host supplies the 720x480 surface. Leave native row padding untouched. */
static inline void gameboy_fullscreen(volatile unsigned *out, unsigned stride,
                                      const unsigned char *frame, unsigned blank)
{
    static const unsigned shades[] = {0xffd0f8e0u, 0xff70c088u, 0xff566834u, 0xff201808u};
    if (stride < GAMEBOY_LCD_WIDTH || stride > 1024u) return;
    for (unsigned y = 0; y < GAMEBOY_LCD_HEIGHT; ++y) {
        volatile unsigned *row = out + y * stride;
        if (!frame || y < GAMEBOY_TOP || y >= GAMEBOY_LCD_HEIGHT - GAMEBOY_TOP) {
            unsigned fill = frame ? 0xff000000u : blank;
            for (unsigned x = 0; x < GAMEBOY_LCD_WIDTH; ++x) row[x] = fill;
            continue;
        }
        const unsigned char *source = frame + (y - GAMEBOY_TOP) / GAMEBOY_SCALE * LCD_WIDTH;
        for (unsigned x = 0; x < GAMEBOY_LEFT; ++x) row[x] = 0xff000000u;
        for (unsigned x = 0; x < LCD_WIDTH; ++x) {
            volatile unsigned *dst = row + GAMEBOY_LEFT + x * GAMEBOY_SCALE;
            unsigned color = shades[source[x] & 3u];
            dst[0] = dst[1] = dst[2] = color;
        }
        for (unsigned x = GAMEBOY_LCD_WIDTH - GAMEBOY_LEFT; x < GAMEBOY_LCD_WIDTH; ++x)
            row[x] = 0xff000000u;
    }
}
#endif
