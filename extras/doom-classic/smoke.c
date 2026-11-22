/* SPDX-License-Identifier: GPL-2.0-only */
/* Host integration test of the same bounded backend built for ARM. */
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB_SIZE (GAME_WIDTH * GAME_HEIGHT * 3)
#define ARENA_SIZE (sizeof(void *) == 4 ? GAME_ARENA32_BYTES : GAME_ARENA64_BYTES)
static unsigned char before[RGB_SIZE], wad[GAME_WAD_BYTES];
static _Alignas(16) unsigned char arena[ARENA_SIZE];

int game_test_forwardmove(void);

static int step(unsigned ticks)
{
    while (ticks--) if (!game_tick()) return 0;
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s /path/to/verified/doom1.wad frame.ppm\n", argv[0]);
        return EXIT_FAILURE;
    }
    FILE *in = fopen(argv[1], "rb");
    if (!in) { perror(argv[1]); return EXIT_FAILURE; }
    int good = fread(wad, 1, sizeof wad, in) == sizeof wad && fgetc(in) == EOF && !ferror(in);
    fclose(in);
    if (!good || !game_start(arena, sizeof arena, wad, sizeof wad) || !step(80)) goto failed;
    memcpy(before, game_frame(), sizeof before);
    game_key(GAME_UP, 1);
    if (!step(12) || game_test_forwardmove() <= 0) {
        fprintf(stderr, "Up did not command forward movement: %d\n", game_test_forwardmove());
        goto failed;
    }
    game_key(GAME_UP, 0);
    if (!step(4)) goto failed;
    if (!memcmp(game_frame(), before, sizeof before)) {
        fputs("Movement did not change the frame\n", stderr);
        return EXIT_FAILURE;
    }
    game_key(GAME_DOWN, 1);
    if (!step(6) || game_test_forwardmove() >= 0) {
        fprintf(stderr, "Down did not command backward movement: %d\n", game_test_forwardmove());
        goto failed;
    }
    game_key(GAME_DOWN, 0);
    if (!step(4)) goto failed;
    unsigned ammo = game_ammo();
    if (ammo != 50) {
        fputs("Expected the starting pistol ammo for E1M1\n", stderr);
        return EXIT_FAILURE;
    }
    game_key(GAME_FIRE, 1);
    if (!step(30)) goto failed;
    game_release_keys();
    if (!step(1) || game_ammo() >= ammo) goto failed;

    FILE *out = fopen(argv[2], "wb");
    if (!out) { perror(argv[2]); return EXIT_FAILURE; }
    int ok = fprintf(out, "P6\n%u %u\n255\n", GAME_WIDTH, GAME_HEIGHT) > 0 &&
             fwrite(game_frame(), 1, RGB_SIZE, out) == RGB_SIZE;
    if (fclose(out) != 0 || !ok) {
        fprintf(stderr, "Failed to write %s\n", argv[2]);
        return EXIT_FAILURE;
    }
    printf("PASS: E1M1, movement and fire, 320x200; %u/%u arena bytes + %u WAD bytes (%zu-bit)\n",
           game_arena_used(), ARENA_SIZE, GAME_WAD_BYTES, sizeof(void *) * 8);
    return EXIT_SUCCESS;

failed:
    fprintf(stderr, "DOOM smoke test failed: %s\n", game_error() ? game_error() : "test assertion");
    return EXIT_FAILURE;
}
