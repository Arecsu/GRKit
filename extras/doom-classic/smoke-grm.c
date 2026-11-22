/* SPDX-License-Identifier: GPL-2.0-only */
/* Emulate the exact DOOM.GRM linked by the production installer parser. */
#include "grkit.h"
#include "module_link.h"
#define GRKIT_DOOM_STREAM_TEST 1
#include "doom_stream.h"

extern const u8 package[], package_end[];
static _Alignas(4096) u8 code[GRM_DOOM_CODE];
static _Alignas(16) u8 data[GRM_DOOM_DATA + GRM_DOOM_BSS];
static const GrkitContext context = {0, 1, 0};
enum { STRIDE = 736, HEIGHT = 480, POOL_BYTES = 10 * 1024 * 1024 };
static u32 pixels[STRIDE * HEIGHT], before[STRIDE * HEIGHT];
static _Alignas(16) u8 mock_pool[2][POOL_BYTES];
static u32 taken, released, fail_alloc, now, held, sounds, audible, audio_done;
static u32 expected_volume=2;
static u32 stereo_wav[DOOM_STREAM_BYTES / 4];
static void *owned;
static void (*app_input)(u32,u32);
static void (*app_tick)(u32);
static void (*app_close)(u32);

static _Noreturn void finish(int code)
{
    register int r0 __asm__("r0") = code;
    register int r7 __asm__("r7") = 1;
    __asm__ volatile("svc 0" : : "r"(r0), "r"(r7) : "memory");
    __builtin_unreachable();
}
static int executable(void *p, u32 size)
{
    register long r0 __asm__("r0") = (long)p;
    register u32 r1 __asm__("r1") = size;
    register u32 r2 __asm__("r2") = 5; /* PROT_READ | PROT_EXEC */
    register u32 r7 __asm__("r7") = 125;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0 == 0;
}
static u32 hash(const char *s)
{
    u32 h = 2166136261u;
    while (*s) h = (h ^ (u8)*s++) * 16777619u;
    return h;
}
static void setting(u32 handle, u32 value)
{
    if (handle != 0 || value != 0) finish(11);
}
static u32 app_start(void (*in)(u32,u32), void (*tick)(u32), void (*end)(u32), u32 arg)
{
    if (arg || !in || !tick || !end) finish(12);
    app_input = in; app_tick = tick; app_close = end;
    return 1;
}
static void *take(u32 bytes)
{
    if (fail_alloc) return 0;
    if (owned || taken >= 2 || bytes > POOL_BYTES || bytes < 8u * 1024 * 1024) finish(13);
    owned = mock_pool[taken++] + 1; /* force the caller to align the returned block */
    return owned;
}
static void give(void *block)
{
    if (block != owned || !owned) finish(14);
    ++released;
    owned = 0;
}
static void clear_pixels(void)
{
    for (u32 i = 0; i < sizeof pixels / sizeof pixels[0]; ++i) pixels[i] = 0;
}
static u32 clock_read(void) { return now; }
static u32 buttons_read(void) { return held; }
static u32 audio_pcm(const short *pcm, u32 level) {
    if (!level) { audio_done = 0; return 0; }
    if (now < audio_done) {
        if (pcm) finish(16); /* never submit into a busy player */
        return GRKIT_APP_AUDIO_BUSY;
    }
    if (!pcm) return GRKIT_APP_AUDIO_STARTED;
    if (!owned || level != expected_volume) finish(16);
    doom_stream_wav(stereo_wav, pcm, level);
    if (stereo_wav[0]!=0x46464952 || stereo_wav[1]!=DOOM_STREAM_BYTES-8 ||
        stereo_wav[5]!=0x00020001 || stereo_wav[6]!=48000 || stereo_wav[10]!=DOOM_STREAM_BYTES-44) finish(16);
    for (u32 i = 11; i < sizeof stereo_wav / sizeof *stereo_wav; ++i) audible |= stereo_wav[i];
    ++sounds;
    audio_done = now + GRKIT_APP_CLOCK_HZ / 1000u * 47u;
    return GRKIT_APP_AUDIO_STARTED;
}
static void ticks(u32 n) {
    while (n--) {
        now += GRKIT_APP_CLOCK_HZ / 1000u * GRKIT_APP_TICK_MS;
        app_tick(0);
    }
}

_Noreturn void _start(void)
{
    struct grm_module module;
    struct grm_symbol imports[] = {
        {hash("grkit_self"), (u32)&context},
        {hash("setting_set"), (u32)setting},
        {hash("ui_app_start"), (u32)app_start},
        {hash("app_memory_take"), (u32)take},
        {hash("app_memory_give"), (u32)give},
        {hash("app_clock"), (u32)clock_read},
        {hash("app_buttons"), (u32)buttons_read},
        {hash("app_audio_pcm"), (u32)audio_pcm},
    };
    u32 failed;
    if (grm_parse(package, (u32)((unsigned long)package_end - (unsigned long)package), &module)) finish(1);
    if (module.data_size + module.bss_size > 200u * 1024u ||
        grm_link(&module, code, data, (u32)code, (u32)data, imports, sizeof imports / sizeof *imports, &failed)) finish(2);
    if (!executable(code, sizeof code)) finish(3);
    const GrkitModule *desc = (void *)(code + module.descriptor);
    const GrkitSubscriber *event = 0;
    const GrkitLayer *layer = 0;
    for (u32 i = 0; i < desc->registration_count; ++i) {
        const GrkitRegistration *r = desc->registrations + i;
        if (r->point == GRKIT_POINT_EVENT) event = r->impl;
        if (r->point == GRKIT_POINT_OVERLAY_LAYER) layer = r->impl;
    }
    if (!event || !layer) finish(4);
    Surface surface = {.data = (u32)pixels, .stride = STRIDE};
    fail_alloc = 1;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, 0, 1);
    if (!app_input || !app_tick || !app_close) finish(5);
    ticks(2);
    layer->paint(&surface, 1);
    if (pixels[0] != 0xff2020b0u || taken || released) finish(15);
    app_close(0);
    clear_pixels();
    fail_alloc = 0;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, 0, 1);
    if (!app_input || !app_tick || !app_close) finish(5);
    ticks(50);
    layer->paint(&surface, 1);
    u32 first = pixels[0], colors = 0;
    for (u32 i = 0; i < sizeof pixels / sizeof pixels[0]; ++i) {
        if (pixels[i] && pixels[i] != first) ++colors;
        before[i] = pixels[i];
    }
    if (first != 0xff000000u || colors < 1000 || pixels[719] != first || pixels[720] ||
        pixels[(HEIGHT - 1)*STRIDE + 719] != first || pixels[(HEIGHT - 1)*STRIDE + 720]) finish(6);
    if (sounds < 3 || !audible) finish(17); /* audible without touching either dial */
    u32 start_sounds = sounds;
    app_input(GRKIT_APP_VOLUME_DOWN, 0);
    app_input(GRKIT_APP_VOLUME_DOWN, 0);
    ticks(4);
    if (sounds != start_sounds || audio_done) finish(18);
    app_input(GRKIT_APP_VOLUME_UP, 0);
    expected_volume=1;
    /* Hold a direction without any logical repeat; then release it. */
    held = (1u << GRKIT_APP_UP) | (1u << GRKIT_APP_RIGHT);
    ticks(18);
    held = 0;
    app_input(GRKIT_APP_OK, 0); /* quick tap without a held sample */
    ticks(15);
    layer->paint(&surface, 1);
    u32 changes = 0;
    for (u32 i = 0; i < sizeof pixels / sizeof pixels[0]; ++i) if (pixels[i] != before[i]) ++changes;
    if (changes < 1000 || sounds < start_sounds + 3) finish(7);
    app_input(GRKIT_APP_VOLUME_DOWN, 0);
    app_close(0);
    clear_pixels();
    layer->paint(&surface, 1);
    if (pixels[0] || released != 1 || taken != 1 || owned) finish(8);
    expected_volume=2;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, 0, 1);
    /* Inject the same logical arrow actions a non-D-pad control can emit. */
    for (u32 i = 0; i < 50; ++i) {
        held = 1u << (i < 25 ? GRKIT_APP_PLUS : GRKIT_APP_MINUS);
        app_input(i < 25 ? GRKIT_APP_UP : GRKIT_APP_DOWN, 0);
        ticks(1);
    }
    held = 0;
    layer->paint(&surface, 1);
    for (u32 i = 0; i < sizeof pixels / sizeof pixels[0]; ++i)
        if (pixels[i] != before[i]) finish(9);
    app_close(0);
    finish(taken == 2 && released == 2 && !owned ? 0 : 10);
}
