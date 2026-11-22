#ifndef GRKIT_DOOM_AUDIO_H
#define GRKIT_DOOM_AUDIO_H
#ifdef GRKIT_GRMOD_PROBE
#include "doom_queue.h"

/* Local 1.21 only. The native completion call site already holds the
   player's mutex. App-side prime/stop take the same mutex. The native WAV
   reference identifies our session; another player owner wins. */
#define DOOM_PLAYER_SLOT 0x5537ea50U
#define DOOM_PLAYER_MUTEX_ARG 0x54019c80U
#define DOOM_PLAYER_DONE 0x5379dc20U
#define DOOM_PLAYER_STOP 0x5379bb48U
#define DOOM_PLAYER_WAV 0xfcU
#define DOOM_DRIVER_NEXT 0x8cU

struct DoomAudio {
    struct DoomQueue queue;
    u32 player, driver, wav;
};

static struct DoomAudio *doom_audio_state(volatile u32 *h) {
    return (struct DoomAudio *)services_word(h,SERVICES_DOOM_STREAM);
}
static u32 doom_audio_slot(const struct DoomAudio *s,u32 index) {
    return (((u32)s+63U)&~31U)+(index-1U)*DOOM_STREAM_STRIDE;
}
static u32 doom_audio_pcm_pointer(const struct DoomAudio *s,u32 index) {
    return doom_audio_slot(s,index)+44U;
}
static void doom_audio_reset(struct DoomAudio *s) {
    doom_queue_clear(&s->queue);
    s->player=s->driver=s->wav=0;
}
static void doom_audio_queue(const struct DoomAudio *s,u32 index) {
    CALL4(0x5396f6d0U)(s->driver,index ? doom_audio_pcm_pointer(s,index) : 0,
                        index ? DOOM_STREAM_BYTES-44U : 0,0);
}
static u32 doom_audio_matches(const struct DoomAudio *s,u32 player,u32 driver) {
    return s->player==player && s->driver==driver && s->wav &&
           BYTE(player,0x35)==5U && WORD(player,DOOM_PLAYER_WAV)==s->wav;
}
static void doom_audio_stop_owned(struct DoomAudio *s) {
    CALL1(DOOM_PLAYER_STOP)(s->player);
    /* Native stop closes the active DMA descriptor. Clear our queued slot
       after that, without touching an unrelated owner's next buffer. */
    u32 pending=WORD(s->driver,DOOM_DRIVER_NEXT);
    if(s->queue.next && pending==doom_audio_pcm_pointer(s,s->queue.next)) doom_audio_queue(s,0);
    doom_audio_reset(s);
}

A32_ENTRY void menu_doom_audio_done(u32 player) {
    volatile u32 *h=menu_header();
    if(h[GRKIT_HOST_SERVICES/4]) {
        struct DoomAudio *s=doom_audio_state(h);
        if(s->player==player && doom_audio_matches(s,player,WORD(player,0xc0))) {
            u32 pending=WORD(s->driver,DOOM_DRIVER_NEXT);
            if(pending) {
                /* Don't release an active buffer on an unrelated or early
                   notification. For our completion, the slot has cleared. */
                if(s->queue.next && pending==doom_audio_pcm_pointer(s,s->queue.next)) return;
            } else {
                doom_queue_complete(&s->queue);
                if(s->queue.next) doom_audio_queue(s,s->queue.next);
                else if(s->queue.active) CALL1(0x5396f700U)(s->driver); /* finish last in flight */
                else doom_audio_stop_owned(s);
                return;
            }
        }
    }
    CALL1(DOOM_PLAYER_DONE)(player);
}

static u32 doom_audio_stream(volatile u32 *h,const short *pcm,u32 level) {
    if(!services_in_app(h) || (level && !ui_app_active(h))) return 0;
    struct DoomAudio *s=doom_audio_state(h);
    u32 player=WORD(DOOM_PLAYER_SLOT,4);
    if((player&3U) || player<0x55000000U || player>0x60000000U-0x110U) return GRKIT_APP_AUDIO_NO_PLAYER;
    u32 gain=0;
    if(level) {
        if(level>3U || ((u32)pcm&1U)) return GRKIT_APP_AUDIO_BAD_CLIP;
        u32 settings=CALL0(0x53241240U)();
        if(settings) gain=CALL1(0x5329f6ecU)(settings);
        if(!gain || gain>20U) return GRKIT_APP_AUDIO_CAMERA_MUTED;
    }

    CALL2(0x539085c8U)(player+0x108U,WORD(DOOM_PLAYER_MUTEX_ARG,0));
    u32 result=GRKIT_APP_AUDIO_BUSY, driver=WORD(player,0xc0);
    if(!driver || WORD(DOOM_PLAYER_SLOT,4)!=player) goto unlock;
    /* A replaced singleton might still be draining our old buffers. Never
       write them again on this boot unless the original driver returns. */
    if(s->player && (s->player!=player || s->driver!=driver)) goto unlock;
    u32 owned=doom_audio_matches(s,player,driver);
    if(!level) {
        if(owned) doom_audio_stop_owned(s);
        else doom_audio_reset(s);
        goto unlock;
    }
    if(!owned) {
        if(doom_audio_busy(player,BYTE(player,0x35),BYTE(player,0x36),BYTE(player,0x38)) ||
           WORD(driver,DOOM_DRIVER_NEXT)) goto unlock;
        if(s->player) doom_audio_reset(s);
    }
    u32 slot=doom_queue_free(&s->queue);
    if(!slot) goto unlock;
    result=GRKIT_APP_AUDIO_STARTED;
    if(!pcm) goto unlock;
    u32 wav=doom_audio_slot(s,slot);
    doom_stream_wav((volatile u32 *)wav,pcm,level);
#ifdef __arm__
    for(u32 p=wav;p<wav+DOOM_STREAM_BYTES;p+=32U)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
#endif
    if(doom_queue_prime(&s->queue,slot)) {
        u32 first=doom_audio_slot(s,s->queue.active);
        /* Reuse the verified WAV start with the saved camera gain, then
           convert its one-shot into a queued session under the same lock. */
        CALL2(0x5379ca14U)(player,gain);
        result=GRKIT_APP_AUDIO_NOT_STARTED;
        if(!CALL2(0x5379e43cU)(player+DOOM_PLAYER_WAV,first)) { doom_audio_reset(s); goto unlock; }
        CALL1(0x5379bfe0U)(player);
        if(BYTE(player,0x35)!=5U) { CALL1(DOOM_PLAYER_STOP)(player); doom_audio_reset(s); goto unlock; }
        s->player=player; s->driver=driver; s->wav=first;
        CALL1(0x5396f6c4U)(driver); /* clear the native one-shot final flag */
        doom_audio_queue(s,s->queue.next);
        result=GRKIT_APP_AUDIO_STARTED;
        volatile u32 *log=services_word(h,SERVICES_DOOM_AUDIO);
        if(!log[0]) {
            log[1]=result; log[2]=gain; log[3]=1U; log[4]=BYTE(player,0x36);
            log[5]=BYTE(player,0x38); log[6]=5U;
            __atomic_store_n(log,1U,__ATOMIC_RELEASE);
        }
    }
unlock:
    CALL1(0x5390871cU)(player+0x108U);
    return result;
}
#endif
#endif
