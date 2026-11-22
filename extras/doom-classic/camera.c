/* SPDX-License-Identifier: GPL-2.0-only */
#include "grkit.h"
#include "grkit_module.h"
#include "engine-session.h"
#include "fullscreen.h"

extern const unsigned char grkit_doom_wad[];
static const u32 volume_max = 3;
/* Only the snapshot and host bookkeeping use the resident script array.
 * The display task never accesses the image-pool allocation. */
static unsigned short snapshot[GAME_WIDTH * GAME_HEIGHT];
static u32 phase, last_clock, previous_physical, game_held;
static void *block, *state;
static u32 open, pending, display, volume, volume_hud, audio_result;
static unsigned char frame_lock;

enum { LOADING, READY, FAILED };

static unsigned long command(enum game_command cmd, enum game_action action, int down)
{
    struct game_request req = {cmd, (unsigned char *)state + DOOM_ENGINE_STATE_BYTES,
                               grkit_doom_wad, action, down};
    return doom_call(state, &req);
}

static void close_engine(void)
{
    if (block) app_memory_give(block);
    block = state = 0;
}

static const u32 buttons[] = {GRKIT_APP_UP, GRKIT_APP_DOWN, GRKIT_APP_LEFT,
    GRKIT_APP_RIGHT, GRKIT_APP_OK, GRKIT_APP_FN};

/* The camera's logical ADJ navigation events can also come from other
 * controls. Only the physical D-pad drives movement. Keep the quick-tap
 * fallback for fire and use. */
static void input(u32 action, u32 arg)
{
    (void)arg;
    if (action == GRKIT_APP_OK || action == GRKIT_APP_FN) pending |= 1u << action;
    if (action != GRKIT_APP_VOLUME_UP && action != GRKIT_APP_VOLUME_DOWN) return;
    u32 level = __atomic_load_n(&volume, __ATOMIC_RELAXED);
    if (action == GRKIT_APP_VOLUME_UP && level < volume_max) ++level;
    if (action == GRKIT_APP_VOLUME_DOWN && level) --level;
    __atomic_store_n(&volume, level, __ATOMIC_RELAXED);
    if (!level) app_audio_pcm(0, 0);
    __atomic_store_n(&volume_hud, 40, __ATOMIC_RELAXED);
}

static void sync_keys(u32 next)
{
    u32 changed = game_held ^ next;
    for (u32 i = 0; i <= GAME_USE; ++i) {
        u32 bit = 1u << buttons[i];
        if (changed & bit) command(GAME_KEY, (enum game_action)i, (next & bit) != 0);
    }
    game_held = next;
}

static void audio_tick(void)
{
    u32 level = __atomic_load_n(&volume, __ATOMIC_RELAXED);
    if (!level) return;
    u32 result = app_audio_pcm(0, level);
    if (result == GRKIT_APP_AUDIO_STARTED) {
        const short *pcm = (const short *)command(GAME_AUDIO, GAME_UP, 3);
        result = pcm ? app_audio_pcm(pcm, level) : GRKIT_APP_AUDIO_NOT_STARTED;
    }
    if (result != GRKIT_APP_AUDIO_BUSY) __atomic_store_n(&audio_result, result, __ATOMIC_RELAXED);
}

static void tick(u32 arg)
{
    (void)arg;
    if (__atomic_load_n(&display, __ATOMIC_ACQUIRE) == FAILED) return;
    if (!state) {
        block = app_memory_take(DOOM_SESSION_BYTES + 15u);
        if (!block) goto failed;
        state = (void *)(((unsigned long)block + 15u) & ~15ul);
        doom_prepare_state(state);
        if (!command(GAME_START, GAME_UP, 0)) goto failed;
        last_clock = app_clock();
        phase = GRKIT_APP_CLOCK_HZ;
    }
    u32 now = app_clock(), dt = now - last_clock;
    last_clock = now;
    /* Cap catch-up at 100 ms so stalls don't monopolize the camera UI. */
    if (dt > GRKIT_APP_CLOCK_HZ / 10u) dt = GRKIT_APP_CLOCK_HZ / 10u;
    phase += dt * 35u;
    if (phase < GRKIT_APP_CLOCK_HZ) { audio_tick(); return; }
    const u32 game_mask = (1u << (GRKIT_APP_FN + 1u)) - (1u << GRKIT_APP_UP);
    u32 physical = app_buttons() & game_mask;
    u32 tap = pending & ~(previous_physical | physical);
    pending = 0;
    previous_physical = physical;
    while (phase >= GRKIT_APP_CLOCK_HZ) {
        phase -= GRKIT_APP_CLOCK_HZ;
        sync_keys(physical | tap);
        if (!command(GAME_TICK, GAME_UP, 0)) goto failed;
        if (tap) sync_keys(physical);
        tap = 0;
    }
    audio_tick();
    u32 hud = __atomic_load_n(&volume_hud, __ATOMIC_RELAXED);
    if (hud) __atomic_store_n(&volume_hud, hud - 1, __ATOMIC_RELAXED);
    if (!__atomic_test_and_set(&frame_lock, __ATOMIC_ACQUIRE)) {
        const unsigned char *rgb = (void *)command(GAME_FRAME, GAME_UP, 0);
        if (rgb) {
            for (u32 i = 0; i < GRKIT_COUNT(snapshot); ++i) {
                snapshot[i] = (unsigned short)((rgb[0] >> 3) | ((rgb[1] >> 2) << 5) | ((rgb[2] >> 3) << 11));
                rgb += 3;
            }
            __atomic_store_n(&display, READY, __ATOMIC_RELEASE);
        }
        __atomic_clear(&frame_lock, __ATOMIC_RELEASE);
    }
    return;
failed:
    __atomic_store_n(&display, FAILED, __ATOMIC_RELEASE);
    app_audio_pcm(0, 0);
    close_engine();
}

static void closed(u32 arg)
{
    (void)arg;
    __atomic_store_n(&open, 0, __ATOMIC_RELEASE);
    app_audio_pcm(0, 0);
    close_engine();
    phase = pending = previous_physical = game_held = 0;
    __atomic_store_n(&volume_hud, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&audio_result, 0, __ATOMIC_RELAXED);
}

void camera_event(u32 event, u32 handle, u32 value)
{
    if (event != GRKIT_EVENT_SETTING_CHANGED || handle != SETTING_RUN || value != 1) return;
    setting_set(SETTING_RUN, 0);
    if (ui_app_start(input, tick, closed, 0)) {
        /* Start audible without relying on a dial action reaching the app. */
        __atomic_store_n(&volume, 2, __ATOMIC_RELAXED);
        __atomic_store_n(&display, LOADING, __ATOMIC_RELEASE);
        __atomic_store_n(&open, 1, __ATOMIC_RELEASE);
    }
}

void camera_paint(const Surface *s, u32 value)
{
    if (!value || !__atomic_load_n(&open, __ATOMIC_ACQUIRE)) return;
    if (__atomic_test_and_set(&frame_lock, __ATOMIC_ACQUIRE)) {
        doom_fullscreen(GRKIT_PIXELS(s->data), s->stride, 0, 0xff181818u);
        return;
    }
    if (__atomic_load_n(&open, __ATOMIC_ACQUIRE)) {
        u32 status = __atomic_load_n(&display, __ATOMIC_ACQUIRE);
        doom_fullscreen_565(GRKIT_PIXELS(s->data), s->stride, status == READY ? snapshot : 0,
                        status == FAILED ? 0xff2020b0u : 0xff181818u);
        u32 audio = __atomic_load_n(&audio_result, __ATOMIC_RELAXED);
        static const u32 audio_colors[] = {0, 0xff66ef55u, 0xffd535dbu, 0xff2525ffu, 0xff31b8f7u, 0xffffa552u, 0xffa8a8a8u};
        if (s->stride >= DOOM_LCD_WIDTH && s->stride <= 1024u && audio && audio < sizeof audio_colors / sizeof *audio_colors)
            for (u32 y = 52; y < 58; ++y)
                for (u32 x = 9; x < 30; ++x) SURFACE_PIXEL(s, x, y) = audio_colors[audio];
        if (s->stride >= DOOM_LCD_WIDTH && s->stride <= 1024u &&
            __atomic_load_n(&volume_hud, __ATOMIC_RELAXED)) {
            u32 level = __atomic_load_n(&volume, __ATOMIC_RELAXED);
            for (u32 i = 0; i < volume_max; ++i)
                for (u32 y = 18u + (volume_max - 1u - i) * 10u; y < 24u + (volume_max - 1u - i) * 10u; ++y)
                    for (u32 x = 9; x < 30; ++x) SURFACE_PIXEL(s, x, y) = i < level ? 0xff76f3d8u : 0xff515151u;
        }
    }
    __atomic_clear(&frame_lock, __ATOMIC_RELEASE);
}
