/* SPDX-License-Identifier: MIT */
#include "grkit.h"
#include "grkit_module.h"
#define PEANUT_GB_12_COLOUR 0
#define ENABLE_SOUND 1
struct gb_s;
static u8 audio_read(struct gb_s *gb,u32 addr);
static void audio_write(struct gb_s *gb,u32 addr,u8 val);
static void audio_div_reset(struct gb_s *gb);
#include "vendor/peanut_gb.h"
#include "dmg-audio.h"
#include "fullscreen.h"
#include "battery.h"

extern const u8 grkit_gameboy_rom[], grkit_gameboy_rom_end[];
extern const u32 grkit_gameboy_save_id[2];
extern __attribute__((returns_twice)) int gameboy_checkpoint(u32 *ctx);
extern _Noreturn void gameboy_escape(u32 *ctx);

struct GameBoySession {
    struct gb_s gb;
    struct DmgAudio audio;
    size_t ram_bytes;
    struct SaveRecord *save;
    u32 save_slot, save_seq, dirty, last_write, last_attempt, attempted;
    u8 frame[LCD_WIDTH * LCD_HEIGHT];
    u8 cart_ram[];
};

/* Only the App task uses the image-pool session. The paint callback uses a
 * resident snapshot, so closing ADJ never frees memory under the painter. */
static void *block;
static struct GameBoySession *session;
static u8 snapshot[LCD_WIDTH * LCD_HEIGHT];
static u32 escape_ctx[10];
static u32 open, display, pending, release_to_arm, last_clock, phase, save_failed;
static u8 held[GRKIT_APP_MINUS + 1], frame_lock;
static u32 volume;

enum { LOADING, READY, FAILED };
/* One DMG frame: round(70224 * GRKIT_APP_CLOCK_HZ / 4194304). */
#define FRAME_TICKS ((u32)((70224ull * GRKIT_APP_CLOCK_HZ + 2097152u) / 4194304u))
#define MAX_CATCHUP_TICKS (3u * FRAME_TICKS)

void *memset(void *dst, int value, size_t bytes)
{
    u8 *d = dst;
    while (bytes--) *d++ = (u8)value;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t bytes)
{
    u8 *d = dst;
    const u8 *s = src;
    while (bytes--) *d++ = *s++;
    return dst;
}

/* Clang can lower aggregate zero initialization to EABI helpers. */
void __aeabi_memclr4(void *dst, size_t bytes)
{
    memset(dst, 0, bytes);
}

void __aeabi_memclr8(void *dst, size_t bytes)
{
    memset(dst, 0, bytes);
}

static struct DmgAudio *sync_audio(struct gb_s *gb)
{
    struct GameBoySession *s=gb->direct.priv;
    dmg_render(&s->audio,gb->counter.apu_cycles);
    gb->counter.apu_cycles=0;
    return &s->audio;
}

static u8 audio_read(struct gb_s *gb,u32 addr) { return dmg_read(sync_audio(gb),addr); }
static void audio_write(struct gb_s *gb,u32 addr,u8 val) { dmg_write(sync_audio(gb),addr,val); }
static void audio_div_reset(struct gb_s *gb) { dmg_div_reset(sync_audio(gb)); }

static void audio_drain(struct DmgAudio *a)
{
    if (!a->level || (!a->primed && a->count<3u)) return;
    for (u32 n=0;n<3u && a->count;++n) {
        u32 result=app_audio_pcm(a->pcm[a->rd],a->level);
        if (result!=GRKIT_APP_AUDIO_STARTED) {
            /* A busy queue retains FIFO order. An unavailable player gets
             * fresh pre-roll after it returns, not stale emulated sound. */
            if (result!=GRKIT_APP_AUDIO_BUSY) a->primed=0;
            return;
        }
        a->primed=1;
        a->rd=(a->rd+1u)&(GB_AUDIO_BLOCKS-1u);
        --a->count;
    }
}

static u32 rom_bytes(void)
{
    return (u32)((uintptr_t)grkit_gameboy_rom_end - (uintptr_t)grkit_gameboy_rom);
}

static uint8_t rom_read(struct gb_s *gb, uint_fast32_t addr)
{
    (void)gb;
    return addr < rom_bytes() ? grkit_gameboy_rom[addr] : 0xff;
}

static uint8_t ram_read(struct gb_s *gb, uint_fast32_t addr)
{
    const struct GameBoySession *s = gb->direct.priv;
    return addr < s->ram_bytes ? s->cart_ram[addr] : 0xff;
}

static void ram_write(struct gb_s *gb, uint_fast32_t addr, uint8_t val)
{
    struct GameBoySession *s = gb->direct.priv;
    if (addr < s->ram_bytes && s->cart_ram[addr] != val) {
        s->cart_ram[addr] = val;
        if (s->save) s->dirty = 1;
    }
}

/* Peanut-GB's error callback must not return. Unwind only to this tick,
 * which can release the session and leave MENU handling to the host. */
static void gb_error(struct gb_s *gb, enum gb_error_e code, uint16_t addr)
{
    (void)gb;
    (void)code;
    (void)addr;
    gameboy_escape(escape_ctx);
}

static void draw_line(struct gb_s *gb, const uint8_t *pixels, uint_fast8_t line)
{
    struct GameBoySession *s = gb->direct.priv;
    if (line < LCD_HEIGHT) memcpy(s->frame + line * LCD_WIDTH, pixels, LCD_WIDTH);
}

static void release_session(void)
{
    if (block) app_memory_give(block);
    block = 0;
    session = 0;
}

static void load_save(struct GameBoySession *s)
{
    u32 key=grkit_gameboy_save_id[0], tag=grkit_gameboy_save_id[1];
    for (u32 slot=0; slot<2; ++slot) {
        struct SaveRecord *r=s->save;
        if (!app_cart_file(key,slot,r,sizeof(*r)+s->ram_bytes,0) ||
            !save_valid(r,key,tag,s->ram_bytes)) continue;
        u32 newer=r->sequence-s->save_seq;
        if (s->save_slot<2 && (!newer || newer>=0x80000000u)) continue;
        memcpy(s->cart_ram,r->ram,s->ram_bytes);
        s->save_seq=r->sequence;
        s->save_slot=slot;
    }
}

static void flush_save(struct GameBoySession *s)
{
    if (!s || !s->dirty) return;
    struct SaveRecord *r=s->save;
    u32 key=grkit_gameboy_save_id[0], tag=grkit_gameboy_save_id[1], seq=s->save_seq+1u;
    u32 slot=s->save_slot==0, bytes=sizeof(*r)+s->ram_bytes;
    r->magic=SAVE_MAGIC; r->key=key; r->tag=tag;
    r->bytes=s->ram_bytes; r->sequence=seq;
    r->reserved[0]=r->reserved[1]=0;
    memcpy(r->ram,s->cart_ram,s->ram_bytes);
    u32 crc=r->crc=save_crc(r,s->ram_bytes);
    s->attempted=1;
    s->last_attempt=app_clock();
    int written=app_cart_file(key,slot,r,bytes,1);
    /* Prove bytes came back from the card, not from the write buffer. */
    if (written) memset(r,0,bytes);
    if (!written || !app_cart_file(key,slot,r,bytes,0) ||
        r->crc!=crc || r->sequence!=seq || !save_valid(r,key,tag,s->ram_bytes)) {
        __atomic_store_n(&save_failed,1,__ATOMIC_RELEASE);
        return;
    }
    s->save_slot=slot;
    s->save_seq=seq;
    s->dirty=s->attempted=0;
    __atomic_store_n(&save_failed,0,__ATOMIC_RELEASE);
}

static int begin_session(void)
{
    const u8 *rom = grkit_gameboy_rom;
    static const u32 ram_sizes[] = {0, 0x800, 0x2000, 0x8000, 0x20000, 0x10000};
    /* gb_init indexes its bank-count tables directly from the header. */
    if (rom_bytes() < 0x150u || rom[0x143] == 0xc0 || rom[0x148] > 8 ||
        rom[0x149] >= sizeof ram_sizes / sizeof *ram_sizes ||
        rom_bytes() != (0x8000u << rom[0x148])) return 0;
    u32 ram_bytes = (rom[0x147] == 5 || rom[0x147] == 6) ? 512u : ram_sizes[rom[0x149]];
    u32 alignment = _Alignof(struct GameBoySession);
    u32 bytes = sizeof *session + ram_bytes;
    u32 backed = ram_bytes && battery_type(rom[0x147]);
    u32 storage = backed ? 31u + sizeof(struct SaveRecord) + ram_bytes : 0;
    block = app_memory_take(bytes + storage + alignment - 1u);
    if (!block) return 0;
    session = (void *)(((uintptr_t)block + alignment - 1u) & ~(alignment - 1u));
    memset(session, 0, bytes);
    session->ram_bytes = ram_bytes;
    session->audio.level=volume;
    session->audio.div=(0xabu<<8)&8191u; /* match Peanut-GB's post-boot DIV */
    session->audio.sample_left=GB_CPU_RATE/GB_AUDIO_RATE;
    session->audio.sample_fraction=GB_CPU_RATE%GB_AUDIO_RATE;
    struct gb_s *gb = &session->gb;
    if (gb_init(gb, rom_read, ram_read, ram_write, gb_error, session) != GB_INIT_NO_ERROR) return 0;
    if (!gb->mbc && gb->cart_ram) gb->enable_cart_ram = 1;
    if (backed && gb->cart_ram) {
        session->save = (void *)(((uintptr_t)(session->cart_ram+ram_bytes)+31u)&~(uintptr_t)31u);
        session->save_slot = 2;
        load_save(session);
    }
    gb_init_lcd(gb, draw_line);
    last_clock = app_clock();
    return 1;
}

static void input(u32 action, u32 arg)
{
    (void)arg;
    if (action >= GRKIT_APP_UP && action <= GRKIT_APP_FN) pending |= 1u << action;
    else if (action==GRKIT_APP_VOLUME_UP || action==GRKIT_APP_VOLUME_DOWN) {
        if (action==GRKIT_APP_VOLUME_UP && volume<3u) ++volume;
        if (action==GRKIT_APP_VOLUME_DOWN && volume) --volume;
        if (session) {
            struct DmgAudio *a=&session->audio;
            a->level=volume;
            if (!volume) {
                app_audio_pcm(0,0);
                a->count=a->rd=a->frames=a->primed=0;
            }
        }
    }
}

static int run_frame(u32 buttons)
{
    static const u8 joypad[] = {
        [GRKIT_APP_UP] = JOYPAD_UP, [GRKIT_APP_DOWN] = JOYPAD_DOWN,
        [GRKIT_APP_LEFT] = JOYPAD_LEFT, [GRKIT_APP_RIGHT] = JOYPAD_RIGHT,
        [GRKIT_APP_OK] = JOYPAD_A, [GRKIT_APP_FN] = JOYPAD_B,
        [GRKIT_APP_DISP] = JOYPAD_START, [GRKIT_APP_PLUS] = JOYPAD_START,
        [GRKIT_APP_MINUS] = JOYPAD_SELECT,
    };
    struct gb_s *gb = &session->gb;
    u8 pad = 0xff;
    for (u32 i = GRKIT_APP_UP; i <= GRKIT_APP_MINUS; ++i) {
        if (held[i] || (buttons & (1u << i))) pad &= ~joypad[i];
        if (held[i]) --held[i];
    }
    gb->direct.joypad = pad;
    __gb_write(gb, 0xff00, gb->hram_io[IO_JOYP]);
    gb->gb_frame = false;
    /* Normal frames take at most one step per four DMG cycles. Allow extra
     * steps for LCD restarts, but don't let a ROM monopolize the App task. */
    for (u32 i = 0; !gb->gb_frame && i < 2u * LCD_FRAME_CYCLES / 4u; ++i) __gb_step_cpu(gb);
    if (!(gb->hram_io[IO_LCDC] & LCDC_ENABLE) || gb->lcd_blank)
        memset(session->frame, 0, sizeof session->frame);
    return gb->gb_frame;
}

static void tick(u32 arg)
{
    (void)arg;
    if (__atomic_load_n(&display, __ATOMIC_ACQUIRE) == FAILED) return;
    if (gameboy_checkpoint(escape_ctx)) goto failed;
    if (!session && !begin_session()) goto failed;

    u32 now = app_clock(), elapsed = now - last_clock;
    last_clock = now;
    if (elapsed > MAX_CATCHUP_TICKS - phase) elapsed = MAX_CATCHUP_TICKS - phase;
    phase += elapsed;
    u32 buttons = app_buttons();
    pending &= ~release_to_arm;
    release_to_arm &= buttons;
    buttons &= ~release_to_arm;
    if (session->dirty==2 && now-session->last_write>=SAVE_IDLE_TICKS &&
        (!session->attempted || now-session->last_attempt>=SAVE_RETRY_TICKS))
        flush_save(session);
    if (phase < FRAME_TICKS) { audio_drain(&session->audio); return; }

    for (u32 i = GRKIT_APP_UP; i <= GRKIT_APP_MINUS; ++i) {
        if (buttons & (1u << i)) held[i] = 0;
        else if (pending & (1u << i)) held[i] = i <= GRKIT_APP_RIGHT ? 4 : 2;
    }
    pending = 0;
    do {
        phase -= FRAME_TICKS;
        if (!run_frame(buttons)) goto failed;
    } while (phase >= FRAME_TICKS);
    audio_drain(sync_audio(&session->gb));
    if (session->dirty==1) { session->last_write=now; session->dirty=2; }

    if (!__atomic_test_and_set(&frame_lock, __ATOMIC_ACQUIRE)) {
        memcpy(snapshot, session->frame, sizeof snapshot);
        __atomic_store_n(&display, READY, __ATOMIC_RELEASE);
        __atomic_clear(&frame_lock, __ATOMIC_RELEASE);
    }
    return;
failed:
    app_audio_pcm(0,0);
    release_session();
    __atomic_store_n(&display, FAILED, __ATOMIC_RELEASE);
}

static void closed(u32 arg)
{
    (void)arg;
    __atomic_store_n(&open, 0, __ATOMIC_RELEASE);
    app_audio_pcm(0,0);
    flush_save(session);
    release_session();
    phase = pending = release_to_arm = 0;
    memset(held, 0, sizeof held);
}

void gameboy_event(u32 event, u32 handle, u32 value)
{
    if (event != GRKIT_EVENT_SETTING_CHANGED || handle != SETTING_RUN || value != 1) return;
    setting_set(SETTING_RUN, 0);
    if (ui_app_start(input, tick, closed, 0)) {
        /* The physical OK that opened ADJ's Run row is not a game tap. */
        release_to_arm = app_buttons();
        last_clock = app_clock();
        volume=2;
        __atomic_store_n(&save_failed, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&display, LOADING, __ATOMIC_RELEASE);
        __atomic_store_n(&open, 1, __ATOMIC_RELEASE);
    }
}

void gameboy_paint(const Surface *s, u32 value)
{
    if (!s || !s->data || (s->data & 3u) || !value || !__atomic_load_n(&open, __ATOMIC_ACQUIRE)) return;
    if (__atomic_test_and_set(&frame_lock, __ATOMIC_ACQUIRE)) {
        gameboy_fullscreen(GRKIT_PIXELS(s->data), s->stride, 0, GAMEBOY_LOADING_COLOR);
        return;
    }
    if (__atomic_load_n(&open, __ATOMIC_ACQUIRE)) {
        u32 status = __atomic_load_n(&display, __ATOMIC_ACQUIRE);
        gameboy_fullscreen(GRKIT_PIXELS(s->data), s->stride, status == READY ? snapshot : 0,
                          status == FAILED ? GAMEBOY_FAILED_COLOR : GAMEBOY_LOADING_COLOR);
        if (status==READY && s->stride>=720u && s->stride<=1024u &&
            __atomic_load_n(&save_failed,__ATOMIC_ACQUIRE)) {
            /* Top border only: the game is still playable while writes retry. */
            volatile u32 *out=GRKIT_PIXELS(s->data);
            for(u32 y=8;y<12;++y)
                for(u32 x=120;x<600;++x) out[y*s->stride+x]=0xff2020b0u;
        }
    }
    __atomic_clear(&frame_lock, __ATOMIC_RELEASE);
}
