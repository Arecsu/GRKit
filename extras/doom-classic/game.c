/* SPDX-License-Identifier: GPL-2.0-only */
#include "game.h"

#if defined(GAME_FREESTANDING)
/* Private AAPCS checkpoint; game-arm.S saves preserved core and VFP registers. */
static _Alignas(8) unsigned checkpoint[26];
__attribute__((returns_twice)) int game_checkpoint(unsigned *context);
__attribute__((noreturn)) void game_escape(unsigned *context);
#define CHECKPOINT() game_checkpoint(checkpoint)
#define ESCAPE() game_escape(checkpoint)
#else
#include <setjmp.h>
static jmp_buf checkpoint;
#define CHECKPOINT() setjmp(checkpoint)
#define ESCAPE() longjmp(checkpoint, 1)
#endif

/* The pinned ARM build captures a few original engine SFX requests. */
static unsigned doom_pending_sfx;
#define DOOM_IMPLEMENTATION
#include "PureDOOM.h"
#ifdef GAME_OPL_SCORE
#include "music-opl.h"
#else
#include "music.h"
static struct mus_mix soundtrack;
#endif

_Static_assert(GAME_AUDIO_RATE == MUSIC_RATE && GAME_AUDIO_RATE == DOOM_SAMPLERATE &&
               GAME_AUDIO_FRAMES == SAMPLECOUNT, "engine audio format changed");
static const unsigned char *music_lump;
static short audio_output[GAME_AUDIO_FRAMES * 2u];

static struct { unsigned position, in_use; } files[4];
static unsigned char *memory;
static const unsigned char *iwad, *image;
static unsigned capacity, used, ms, ms_remainder, held, attempted, active;
static const char *failure;

static void fail(const char *reason)
{
    failure = reason;
    active = 0;
    image = 0;
    ESCAPE();
}
static void engine_exit(int code) { fail(code ? "DOOM engine error" : "DOOM exited"); }
static void discard_log(const char *s) { (void)s; }

static void *allocate(int bytes)
{
    if (bytes < 0 || (unsigned)bytes > capacity - used) fail("DOOM arena exhausted");
    void *p = memory + used;
    used += ((unsigned)bytes + 15u) & ~15u;
    return p;
}
/* PureDOOM manages its own zone. The outer allocations belong to the session. */
static void release(void *p) { (void)p; }

static char *environment(const char *name)
{
    if (!doom_strcmp(name, "HOME") || !doom_strcmp(name, "DOOMWADDIR")) return ".";
    return 0;
}
static void *wad_open(const char *path, const char *mode)
{
    if (doom_strcmp(mode, "rb") || (doom_strcmp(path, "./doom1.wad") && doom_strcmp(path, "doom1.wad"))) return 0;
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
        if (files[i].in_use) continue;
        files[i].in_use = 1;
        files[i].position = 0;
        return &files[i];
    }
    return 0;
}
static void wad_close(void *file)
{
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i)
        if (file == &files[i]) { files[i].in_use = 0; return; }
}
static int wad_slot(void *file)
{
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i)
        if (file == &files[i] && files[i].in_use) return (int)i;
    return -1;
}
static int wad_read(void *file, void *dst, int count)
{
    int slot = wad_slot(file);
    if (slot < 0 || count < 0) return -1;
    unsigned pos = files[slot].position, len = (unsigned)count;
    if (len > GAME_WAD_BYTES - pos) len = GAME_WAD_BYTES - pos;
    doom_memcpy(dst, iwad + pos, len);
    files[slot].position = pos + len;
    return (int)len;
}
static int wad_write(void *file, const void *data, int count)
{
    (void)file; (void)data; (void)count;
    return -1;
}
static int wad_tell(void *file)
{
    int slot = wad_slot(file);
    return slot < 0 ? -1 : (int)files[slot].position;
}
static int wad_eof(void *file)
{
    int pos = wad_tell(file);
    return pos < 0 || pos == (int)GAME_WAD_BYTES;
}
static int wad_seek(void *file, int offset, doom_seek_t origin)
{
    int slot = wad_slot(file), base;
    if (slot < 0) return -1;
    switch (origin) {
        case DOOM_SEEK_SET: base = 0; break;
        case DOOM_SEEK_CUR: base = (int)files[slot].position; break;
        case DOOM_SEEK_END: base = (int)GAME_WAD_BYTES; break;
        default: return -1;
    }
    if (offset < -base || offset > (int)GAME_WAD_BYTES - base) return -1;
    files[slot].position = (unsigned)(base + offset);
    return 0;
}
static void time_ms(int *sec, int *usec)
{
    *sec = 1 + (int)(ms / 1000);
    *usec = (int)(ms % 1000) * 1000;
}

int game_start(void *arena, unsigned bytes, const void *wad, unsigned wad_bytes)
{
    if (attempted) return (int)active;
    const unsigned char *p = wad;
    if (!arena || ((unsigned long)arena & 15u) || bytes < 16 || !p ||
        wad_bytes != GAME_WAD_BYTES || p[0] != 'I' || p[1] != 'W' || p[2] != 'A' || p[3] != 'D') {
        failure = "Invalid arena or IWAD";
        return 0;
    }
    failure = 0;
    attempted = 1;
    memory = arena;
    capacity = bytes & ~15u;
    iwad = wad;
    if (CHECKPOINT()) return 0;
    doom_set_print(discard_log);
    doom_set_malloc(allocate, release);
    doom_set_file_io(wad_open, wad_close, wad_read, wad_write, wad_seek, wad_tell, wad_eof);
    doom_set_getenv(environment);
    doom_set_exit(engine_exit);
    doom_set_gettime(time_ms);
    static char *args[] = {"doom", "-iwad", "doom1.wad", "-warp", "1", "1", "-nosound", "-nomusic"};
    doom_init(sizeof args / sizeof args[0], args,
              DOOM_FLAG_HIDE_MOUSE_OPTIONS | DOOM_FLAG_HIDE_SOUND_OPTIONS | DOOM_FLAG_HIDE_MUSIC_OPTIONS);
    active = 1;
    return 1;
}

void game_key(enum game_action action, int down)
{
    static const doom_key_t keys[] = {DOOM_KEY_UP_ARROW, DOOM_KEY_DOWN_ARROW, DOOM_KEY_LEFT_ARROW,
        DOOM_KEY_RIGHT_ARROW, DOOM_KEY_CTRL, DOOM_KEY_SPACE};
    if (!active || (unsigned)action >= sizeof keys / sizeof keys[0]) return;
    unsigned bit = 1u << action;
    if (!!(held & bit) == !!down) return;
    if (down) { held |= bit; doom_key_down(keys[action]); }
    else { held &= ~bit; doom_key_up(keys[action]); }
}
void game_release_keys(void)
{
    for (unsigned action = GAME_UP; action <= GAME_USE; ++action) game_key((enum game_action)action, 0);
}
int game_tick(void)
{
    if (!active || CHECKPOINT()) return 0;
    /* Carry the fractional millisecond instead of drifting by 15 ms/sec. */
    ms += 28;
    ms_remainder += 20;
    if (ms_remainder >= 35) { ms_remainder -= 35; ++ms; }
    doom_force_update();
    image = doom_get_framebuffer(3);
    return 1;
}
const unsigned char *game_frame(void) { return image; }
unsigned game_arena_used(void) { return used; }
unsigned game_ammo(void) { return active ? (unsigned)players[consoleplayer].ammo[am_clip] : 0; }
const char *game_error(void) { return failure; }

static short clamp_pcm(int sample)
{
    /* Leave headroom for the camera's per-app volume setting while lifting
       quieter sound effects. A soft knee avoids flattening loud attacks. */
    int m=sample<0 ? -sample : sample;
    if(m>24576) m=24576+((m-24576)>>3);
    if(m>32767) m=32767;
    return (short)(sample<0 ? -m : m);
}

const short *game_audio(unsigned mask)
{
    if (!active) return 0;
    const short *fx = doom_get_sound_buffer();
    if (music_lump != mus_data) {
        music_lump = mus_data;
#ifdef GAME_OPL_SCORE
        opl_load(music_lump,(unsigned)mus_header.scoreStart+mus_header.scoreLen);
#else
        mus_restart(&soundtrack, music_lump ? music_lump + mus_header.scoreStart : 0, mus_header.scoreLen);
#endif
    }
    for (unsigned i = 0; i < GAME_AUDIO_FRAMES * 2u; i += 2) {
        int l = 0, r = 0;
#ifdef GAME_OPL_SCORE
        if (mus_playing) l = r = opl_sample(mus_loop);
#else
        if (mus_playing) mus_sample(&soundtrack, mus_loop, &l, &r);
#endif
        if (!(mask & 2u)) l = r = 0;
        if (mask & 1u) { l += (3 * fx[i]) / 2; r += (3 * fx[i+1]) / 2; }
        audio_output[i] = clamp_pcm(l);
        audio_output[i+1] = clamp_pcm(r);
    }
    return audio_output;
}

#ifndef GAME_FREESTANDING
/* Host smoke check of the direction actually given to the player. */
int game_test_forwardmove(void) { return players[consoleplayer].cmd.forwardmove; }
#endif

unsigned long game_dispatch(void *request)
{
    const struct game_request *r = request;
    switch (r->command) {
    case GAME_START: return game_start(r->arena, GAME_ARENA32_BYTES, r->wad, GAME_WAD_BYTES);
    case GAME_TICK: return game_tick();
    case GAME_KEY: game_key(r->action, r->down); return 0;
    case GAME_FRAME: return (unsigned long)game_frame();
    case GAME_ERROR: return (unsigned long)game_error();
    case GAME_AMMO: return game_ammo();
    case GAME_SFX: { unsigned cue = doom_pending_sfx; doom_pending_sfx = 0; return cue; }
    case GAME_AUDIO: return (unsigned long)game_audio((unsigned)r->down);
    }
    return 0;
}
