/* SPDX-License-Identifier: GPL-2.0-only */
/* Offline test: decode/synthesize every MUS score from the verified IWAD. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "music.h"

static unsigned char wad[GAME_WAD_BYTES];
static uint32_t le(const unsigned char *p, unsigned bytes)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < bytes; ++i) v |= (uint32_t)p[i] << (8u*i);
    return v;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    int correct_size = fread(wad, 1, sizeof wad, f) == sizeof wad && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!correct_size || memcmp(wad, "IWAD", 4)) return 2;
    unsigned count = le(wad + 4, 4), dir = le(wad + 8, 4), tracks = 0;
    if (dir > sizeof wad || count > (sizeof wad - dir) / 16u) return 2;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *entry = wad + dir + i*16u;
        unsigned begin = le(entry, 4), bytes = le(entry + 4, 4);
        if (begin > sizeof wad || bytes > sizeof wad - begin) return 2;
        if (bytes < 16 || memcmp(wad + begin, "MUS\x1a", 4)) continue;
        unsigned start = le(wad + begin + 6, 2), len = le(wad + begin + 4, 2);
        if (start > bytes || len > bytes - start || !len) return 2;
        struct mus_mix m = {0};
        mus_restart(&m, wad + begin + start, len);
        unsigned audible = 0;
        /* Allow time for intros, fades, and song-start delays. */
        for (unsigned frame = 0; frame < MUSIC_RATE * 20u; ++frame) {
            int left = 0, right = 0;
            mus_sample(&m, 1, &left, &right);
            audible += left != 0 || right != 0;
            if (!m.at) {
                fprintf(stderr, "MUS parse stopped: %.8s\n", (const char *)entry + 8);
                return 3;
            }
        }
        if (audible < MUSIC_RATE) {
            fprintf(stderr, "MUS track is silent: %.8s\n", (const char *)entry + 8);
            return 4;
        }
        ++tracks;
    }
    if (tracks < 10) return 5;
    printf("PASS: %u shareware MUS tracks produced audio\n", tracks);
    return 0;
}
