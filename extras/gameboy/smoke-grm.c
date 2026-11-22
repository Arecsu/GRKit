/* SPDX-License-Identifier: MIT */
/* Run a production, relocated GAMEBOY.GRM against a mock ADJ app host. */
#include "grkit.h"
#include "module_link.h"

extern const u8 package[], package_end[];
extern const u32 test_variant;
static _Alignas(4096) u8 code[GRM_DOOM_CODE];
static _Alignas(16) u8 data[GRM_DOOM_DATA + 60u * 1024u];
static const GrkitContext context = {17, 1, 0};
enum { STRIDE = 736, HEIGHT = 480, POOL_BYTES = 200 * 1024 };
static u32 pixels[STRIDE * HEIGHT], initial[STRIDE * HEIGHT];
static _Alignas(16) u8 pool[POOL_BYTES];
static u32 launches, taken, released, fail_alloc, fail_open, now, buttons;
enum { SAVE_BYTES = 32u + 32768u, SAVE_MARK = 32u + 3u*8192u };
static u8 saves[2][SAVE_BYTES];
static u32 cart_key, save_valid_bits, fail_write, write_count, stale_read;
static u32 audio_blocks, audio_stops, audio_owned, audio_heard, audio_busy, rejected_hash;
static void *owned;
static void (*app_input)(u32,u32);
static void (*app_tick)(u32);
static void (*app_close)(u32);

static _Noreturn void finish(int status)
{
    register int r0 __asm__("r0") = status;
    register u32 r7 __asm__("r7") = 1;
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
    if (handle != context.settings || value != 0) finish(11);
}

static u32 app_start(void (*in)(u32,u32), void (*tick)(u32), void (*end)(u32), u32 arg)
{
    if (arg || !in || !tick || !end || app_tick) finish(12);
    ++launches;
    if (fail_open) return 0;
    app_input = in;
    app_tick = tick;
    app_close = end;
    return 1;
}

static void close_app(void)
{
    if (!app_close) finish(16);
    app_close(0);
    app_input = 0;
    app_tick = app_close = 0;
}

static void *take(u32 bytes)
{
    if (fail_alloc) return 0;
    if (owned || bytes >= sizeof pool || bytes < 39u * 1024u) finish(13);
    ++taken;
    owned = pool + 1; /* Force the module to align the returned pointer. */
    return owned;
}

static void give(void *block)
{
    if (block != owned || !owned || audio_owned) finish(14);
    ++released;
    owned = 0;
    /* Retain contents to test that allocating the same block resets cart RAM. */
}

static u32 cart_file(u32 key,u32 slot,void *data,u32 bytes,u32 write)
{
    if (test_variant==3) return 0; /* Don't mutate the user's bundled-ROM test. */
    if (test_variant!=4 || !owned || slot>1 || bytes!=SAVE_BYTES || ((u32)data&31u)) finish(40);
    if (cart_key && key!=cart_key) finish(41);
    cart_key=key;
    u8 *p=data;
    if (write) {
        ++write_count;
        if (fail_write) return 0;
        for (u32 i=0;i<bytes;++i) saves[slot][i]=p[i];
        save_valid_bits|=1u<<slot;
    } else {
        if (!(save_valid_bits&(1u<<slot))) return 0;
        if (!stale_read) for (u32 i=0;i<bytes;++i) p[i]=saves[slot][i];
    }
    return 1;
}

static u32 audio_pcm(const short *pcm,u32 level)
{
    if (!level) { ++audio_stops; audio_owned=0; rejected_hash=0; return 0; }
    if (!owned || !pcm || level>3 || ((u32)pcm&1u)) finish(50);
    u32 h=1, tone=0;
    for (u32 i=0;i<512;++i) {
        int l=pcm[2*i], r=pcm[2*i+1];
        if (test_variant==4 && r) finish(51); /* Left-only DMG output. */
        tone|=(l>128 || l<-128 || r>128 || r<-128);
        h=h*31u+(u32)l+19u*(u32)r;
    }
    if (rejected_hash && rejected_hash!=h) finish(52);
    if (audio_busy) { rejected_hash=h; return GRKIT_APP_AUDIO_BUSY; }
    rejected_hash=0;
    audio_heard+=tone;
    ++audio_blocks;
    audio_owned=1;
    return GRKIT_APP_AUDIO_STARTED;
}

static u32 clock_read(void) { return now; }
static u32 buttons_read(void) { return buttons; }
static void advance(u32 ticks)
{
    if (!app_tick) finish(15);
    now += ticks;
    app_tick(0);
}

static void step(u32 count)
{
    while (count--) advance(GRKIT_APP_CLOCK_HZ / 1000u * GRKIT_APP_TICK_MS);
}

static void clear_pixels(void)
{
    for (u32 i = 0; i < STRIDE * HEIGHT; ++i) pixels[i] = 0;
}

static u32 diff_pixels(void)
{
    u32 changed = 0;
    for (u32 i = 0; i < STRIDE * HEIGHT; ++i) changed += pixels[i] != initial[i];
    return changed;
}

static u32 view_pixel(u32 x, u32 y) { return pixels[(24u + y) * STRIDE + 120u + x]; }

static u32 view_hash(void)
{
    u32 h = 2166136261u;
    for (u32 y = 0; y < 432u; y += 3u)
        for (u32 x = 0; x < 480u; x += 3u) h = (h ^ view_pixel(x, y)) * 16777619u;
    return h;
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
        {hash("app_cart_file"), (u32)cart_file},
        {hash("app_audio_pcm"), (u32)audio_pcm},
    };
    u32 failed;
    if (grm_parse(package, (u32)((unsigned long)package_end - (unsigned long)package), &module)) finish(1);
    if (module.code_size > 5u * 1024u * 1024u || module.data_size > 64u * 1024u ||
        module.bss_size >= 60u * 1024u || module.data_size + module.bss_size > sizeof data ||
        grm_link(&module, code, data, (u32)code, (u32)data, imports, sizeof imports / sizeof *imports, &failed)) finish(2);
    if (!executable(code, module.code_size)) finish(3);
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

    if (test_variant == 3) {
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        step(350);
        layer->paint(&surface, 1);
        u32 different = 0, first = view_pixel(0, 0);
        for (u32 x = 0; x < 480; x += 3)
            for (u32 y = 0; y < 432; y += 3) different += view_pixel(x, y) != first;
        if (!different || pixels[0] != 0xff000000u || taken != 1 || !owned || !audio_heard) finish(30);
        close_app();
        finish(taken == 1 && released == 1 && !owned ? 0 : 7);
    }

    if (test_variant==4) {
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        audio_busy=1;
        step(8);
        if (!rejected_hash || audio_blocks) finish(53);
        audio_busy=0;
        step(1);
        if (audio_blocks!=3 || !audio_heard) finish(54);
        app_input(GRKIT_APP_VOLUME_DOWN,0);
        app_input(GRKIT_APP_VOLUME_DOWN,0);
        if (audio_stops!=1 || audio_owned) finish(55);
        step(16);
        if (audio_blocks!=3) finish(56);
        if (write_count!=1 || saves[0][SAVE_MARK]!=1 || save_valid_bits!=1) finish(42);
        close_app();
        if (write_count!=1) finish(43); /* No rewrite of unchanged RAM. */
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        step(4);
        close_app(); /* Close flushes before the debounce delay. */
        if (write_count!=2 || saves[1][SAVE_MARK]!=2 || save_valid_bits!=3) finish(44);
        saves[1][SAVE_MARK]^=0x80; /* Torn/corrupt newest file. */
        fail_write=1;
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        step(25);
        layer->paint(&surface,1);
        if (write_count!=3 || pixels[8u*STRIDE+120u]!=0xff2020b0u) finish(45);
        step(10);
        if (write_count!=3 || saves[0][SAVE_MARK]!=1) finish(46);
        fail_write=0;
        step(81); /* Retry, recovering from the last good slot. */
        layer->paint(&surface,1);
        if (write_count!=4 || saves[1][SAVE_MARK]!=2 || pixels[8u*STRIDE+120u]!=0xff000000u) finish(47);
        close_app();
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        step(4);
        stale_read=1; /* Device falsely says it copied data. */
        step(25);
        layer->paint(&surface,1);
        if (write_count!=5 || pixels[8u*STRIDE+120u]!=0xff2020b0u || saves[1][SAVE_MARK]!=2) finish(48);
        stale_read=0;
        close_app();
        if (write_count!=6 || saves[0][SAVE_MARK]!=3) finish(57);
        finish(taken==4 && released==4 && !owned ? 0 : 49);
    }

    if (test_variant) {
        event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
        step(10);
        layer->paint(&surface, 1);
        if (test_variant == 1) { /* Invalid opcode unwinds and releases once. */
            if (pixels[0] != 0xff2020b0u || taken != 1 || released != 1 || owned) finish(5);
        } else { /* LCD off + no IRQ HALT spans frames, without fetching the bad next opcode. */
            if (pixels[0] != 0xff000000u || view_pixel(0, 0) != 0xffd0f8e0u || released || !owned) finish(6);
        }
        close_app();
        finish(taken == 1 && released == 1 && !owned ? 0 : 7);
    }

    fail_open = 1;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 0);
    if (launches) finish(17);
    event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
    layer->paint(&surface, 1);
    if (launches != 1 || app_tick || pixels[0] || taken) finish(18);
    fail_open = 0;
    fail_alloc = 1;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
    step(2);
    layer->paint(&surface, 1);
    if (pixels[0] != 0xff2020b0u || taken || released) finish(19);
    close_app();

    fail_alloc = 0;
    now = 0xfff80000u;
    buttons = 1u << GRKIT_APP_OK;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
    app_input(GRKIT_APP_OK, 0);
    advance(0);
    layer->paint(&surface, 1);
    if (pixels[0] != 0xff181818u) finish(20);
    step(10); /* Include clock wrap; launch OK is still held, but ignored. */
    layer->paint(&surface, 1);
    u32 x = 0;
    while (x < 480u && view_pixel(x, 48) == view_pixel(0, 48)) ++x;
    if (pixels[0] != 0xff000000u || pixels[STRIDE*23 + 120] != 0xff000000u ||
        pixels[STRIDE*456 + 599] != 0xff000000u || pixels[STRIDE*72 + 119] != 0xff000000u ||
        pixels[STRIDE*72 + 600] != 0xff000000u || pixels[720] || pixels[479*STRIDE + 735] ||
        x >= 480u || x % 3u || view_pixel(x, 48) != view_pixel(x + 2u, 50)) finish(21);
    for (u32 i = 0; i < STRIDE * HEIGHT; ++i) initial[i] = pixels[i];
    buttons = 0;
    step(3);
    layer->paint(&surface, 1);
    if (diff_pixels()) finish(22); /* Releasing ignored OK didn't change the palette. */

    buttons = 1u << GRKIT_APP_OK;
    app_input(GRKIT_APP_OK, 0);
    step(10);
    layer->paint(&surface, 1);
    if (diff_pixels() != 480u * 432u) finish(23); /* A invert persists for a raw hold. */
    buttons = 0;
    step(1);
    layer->paint(&surface, 1);
    if (diff_pixels()) finish(24); /* No synthetic extension of an observed raw hold. */

    app_input(GRKIT_APP_OK, 0); /* Quick tap released before raw sampling. */
    advance(0); /* A tick without a due frame must retain the pending tap. */
    advance(669708u);
    layer->paint(&surface, 1);
    if (diff_pixels() != 480u * 432u) finish(25);
    step(3);
    layer->paint(&surface, 1);
    if (diff_pixels()) finish(26);

    buttons = 1u << GRKIT_APP_PLUS;
    step(6);
    layer->paint(&surface, 1);
    if (diff_pixels() != 480u * 432u) finish(27);
    buttons = 0;
    advance(0xffffffffu); /* Large stall is bounded; playback resumes. */
    layer->paint(&surface, 1);
    if (diff_pixels()) finish(28);

    u32 diagonal = (1u << GRKIT_APP_RIGHT) | (1u << GRKIT_APP_UP);
    buttons = diagonal;
    advance(0xffffffffu);
    layer->paint(&surface, 1);
    if (diff_pixels() < 1000u) finish(29);
    u32 after_stall = view_hash();
    close_app();
    clear_pixels();
    layer->paint(&surface, 1);
    if (pixels[0] || taken != 1 || released != 1 || owned) finish(30);
    buttons = 0;
    event->handle(GRKIT_EVENT_SETTING_CHANGED, context.settings, 1);
    step(10);
    layer->paint(&surface, 1);
    if (diff_pixels()) finish(31); /* Input, VRAM, and MBC3 cart RAM restarted. */
    buttons = diagonal;
    advance(3u * 669708u);
    layer->paint(&surface, 1);
    if (view_hash() != after_stall) finish(33); /* The long stall advanced exactly three frames. */
    close_app();
    finish(taken == 2 && released == 2 && !owned ? 0 : 32);
}
