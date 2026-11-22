/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GRKIT_DOOM_GAME_H
#define GRKIT_DOOM_GAME_H

#define GAME_WAD_BYTES 4196020u
#define GAME_ARENA32_BYTES (8u * 1024 * 1024)
#define GAME_ARENA64_BYTES (16u * 1024 * 1024)
#define GAME_WIDTH 320u
#define GAME_HEIGHT 200u

enum game_action { GAME_UP, GAME_DOWN, GAME_LEFT, GAME_RIGHT, GAME_FIRE, GAME_USE };

/* One engine session per loaded image. Both caller-owned buffers must remain
 * alive for that session. The IWAD must be the verified shareware DOOM1.WAD.
 * All calls, including frame reads, must be serialized by the caller. */
int game_start(void *arena, unsigned bytes, const void *wad, unsigned wad_bytes);
void game_key(enum game_action action, int down);
void game_release_keys(void);
int game_tick(void); /* Exactly one 35 Hz game tic. */
const unsigned char *game_frame(void); /* RGB, valid until the next tick. */
unsigned game_arena_used(void);
unsigned game_ammo(void);
const char *game_error(void);

/* Interleaved signed 16-bit stereo. A pull advances the audio clock by
 * one block. Mask 1 = effects, 2 = music, 3 = mixed. */
#define GAME_AUDIO_RATE 11025u
#define GAME_AUDIO_FRAMES 512u
const short *game_audio(unsigned mask);

/* Private ABI between the local ARM host and the position-independent game. */
enum game_command { GAME_START, GAME_TICK, GAME_KEY, GAME_FRAME, GAME_ERROR, GAME_AMMO, GAME_SFX, GAME_AUDIO };
struct game_request {
    enum game_command command;
    void *arena;
    const void *wad;
    enum game_action action;
    int down;
};
unsigned long game_dispatch(void *request);

#endif
