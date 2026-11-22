/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GRKIT_DOOM_FULLSCREEN_H
#define GRKIT_DOOM_FULLSCREEN_H
#include "game.h"

#define DOOM_LCD_WIDTH 720u
#define DOOM_LCD_HEIGHT 480u
#define DOOM_VIEW_WIDTH 640u
#define DOOM_VIEW_LEFT ((DOOM_LCD_WIDTH - DOOM_VIEW_WIDTH) / 2u)

/* The caller must validate the native 720x480 canvas and its accessible
 * buffer length. Pixels use the native byte order R, G, B, A. */
static inline void doom_fullscreen(volatile unsigned *out, unsigned stride,
                                   const unsigned char *rgb, unsigned blank)
{
    if (!out || stride < DOOM_LCD_WIDTH || stride > 1024u) return;
    for (unsigned y = 0; y < DOOM_LCD_HEIGHT; ++y) {
        volatile unsigned *row = out + y * stride;
        if (!rgb) {
            for (unsigned x = 0; x < DOOM_LCD_WIDTH; ++x) row[x] = blank;
            continue;
        }
        const unsigned char *source = rgb + (y * GAME_HEIGHT / DOOM_LCD_HEIGHT) * GAME_WIDTH * 3u;
        for (unsigned x = 0; x < DOOM_VIEW_LEFT; ++x) row[x] = 0xff000000u;
        for (unsigned x = 0; x < GAME_WIDTH; ++x) {
            unsigned color = 0xff000000u | source[0] | (unsigned)source[1] << 8 | (unsigned)source[2] << 16;
            row[DOOM_VIEW_LEFT + 2u*x] = row[DOOM_VIEW_LEFT + 2u*x + 1u] = color;
            source += 3;
        }
        for (unsigned x = DOOM_VIEW_LEFT + DOOM_VIEW_WIDTH; x < DOOM_LCD_WIDTH; ++x) row[x] = 0xff000000u;
    }
}

/* Store the live snapshot in RGB565 to leave script memory for audio DMA. */
static inline void doom_fullscreen_565(volatile unsigned *out, unsigned stride,
                                       const unsigned short *rgb, unsigned blank)
{
    if (!rgb) { doom_fullscreen(out,stride,0,blank); return; }
    if (!out || stride < DOOM_LCD_WIDTH || stride > 1024u) return;
    for (unsigned y = 0; y < DOOM_LCD_HEIGHT; ++y) {
        volatile unsigned *row = out + y * stride;
        const unsigned short *source = rgb + (y * GAME_HEIGHT / DOOM_LCD_HEIGHT) * GAME_WIDTH;
        for (unsigned x = 0; x < DOOM_VIEW_LEFT; ++x) row[x] = 0xff000000u;
        for (unsigned x = 0; x < GAME_WIDTH; ++x) {
            unsigned px=source[x], r=px&31u, g=(px>>5)&63u, b=px>>11;
            unsigned color=0xff000000u | (r<<3) | (r>>2) | (g<<10) | ((g>>4)<<8) | (b<<19) | ((b>>2)<<16);
            row[DOOM_VIEW_LEFT+2u*x]=row[DOOM_VIEW_LEFT+2u*x+1u]=color;
        }
        for (unsigned x = DOOM_VIEW_LEFT + DOOM_VIEW_WIDTH; x < DOOM_LCD_WIDTH; ++x) row[x] = 0xff000000u;
    }
}
#endif
