#ifndef GRKIT_APP_PLAYBACK_H
#define GRKIT_APP_PLAYBACK_H
/* Exact GR IV 1.21 GRMod build, App task only. See playback-host.md. The
   stock gallery, not the app, owns lens, live view and power transitions. */
#include "app_menu_hold.h"
#define PB_MODE_MASK 0xff000000U
#define PB_MODE 0x04000000U
#define PB_OPEN_EVENT 0x89U
#define PB_SHOOT_EVENT 0x8aU
#define PB_TIMEOUT (4U*GRKIT_APP_CLOCK_HZ)
#define PB_RETURN_TIMEOUT GRKIT_APP_CLOCK_HZ
#define PB_MENU_SWITCH 5U
#define PB_DISP_SWITCH 4U
#define PB_SINGLE_VTABLE 0x53dc2db0U
#define PB_ERROR_VTABLE 0x53dc4638U
#define PB_CANVAS_DRAW 0x535919d4U

u32 grkit_export_app_clock(void);
static u32 playback_dispatcher(void) { return CALL1(0x53240e20U)(CALL0(0x53240cacU)()); }
static void playback_post(u32 dispatcher,u32 event) { CALL4(0x5325eb24U)(dispatcher,event,0,0); }
static u32 playback_switch_down(u32 id) { return BYTE(DIAL_SWITCHES,DIAL_SWITCH_STATES+8U*id)==2U; }
static u32 app_menu_exit_held(volatile u32 *h) {
    volatile u32 *pb=playback_state(h);
    return app_menu_hold(pb+PB_HOLD_STATE,pb+PB_HOLD_START,grkit_export_app_clock(),
                         playback_switch_down(PB_MENU_SWITCH));
}
static void playback_offer(volatile u32 *h) {
    volatile u32 *pb=playback_state(h);
    for(u32 i=0;i<PB_WORDS;++i) pb[i]=0;
    /* Holding DISP on Run deliberately selects the working shooting host. */
    u32 page=h[GRKIT_HOST_MODULE/4], pages=h[GRKIT_HOST_MODULE_PAGE_COUNT/4];
    if(playback_switch_down(PB_DISP_SWITCH) || pages>GRKIT_HOST_MODULE_PAGES_WORDS/3U || page>=pages) return;
    pb[PB_SETTING]=h[GRKIT_HOST_MODULE_PAGES/4+page*3U+1U];
    pb[PB_PHASE]=PB_REQUEST;
}
static u32 playback_canvas_candidate(u32 canvas) {
    return canvas && BYTE(canvas,0x9e) && !WORD(canvas,0x20) && !WORD(canvas,0x24) &&
           WORD(canvas,0x28)==720U && WORD(canvas,0x2c)==480U;
}
/* Only dereference a canvas registered to the *current* owner. Before
   qualification, request one dirty draw from each matching candidate. */
static u32 playback_invalidate(u32 owner,u32 canvas) {
    for(u32 i=0;i<6U;++i) {
        u32 c=WORD(owner,4U+0x30U*i);
        if(canvas && c!=canvas) continue;
        if(playback_canvas_candidate(c)) {
            UI_APP_REDRAW(c);
            if(canvas) return 1;
        }
    }
    return 0;
}
static void playback_finish(volatile u32 *h,u32 dispatcher,u32 owner,u32 to_shoot) {
    ui_close(h);
    if(to_shoot && owner) {
        volatile u32 *pb=playback_state(h);
        pb[PB_OWNER]=owner; pb[PB_SINCE]=grkit_export_app_clock();
        pb[PB_PHASE]=PB_RETURN;
        playback_post(dispatcher,PB_SHOOT_EVENT);
    }
}
static u32 playback_tick(volatile u32 *h,u32 fn) {
    volatile u32 *pb=playback_state(h);
    u32 phase=pb[PB_PHASE];
    if(phase==PB_NONE) return 0;
    u32 dispatcher=playback_dispatcher(), time=grkit_export_app_clock();
    if(!dispatcher || !fn || services_suspended(h,fn)) { ui_close(h); return 1; }
    u32 id=CALL1(0x5325eec0U)(dispatcher);
    u32 in_playback=(id&PB_MODE_MASK)==PB_MODE;
    u32 owner=in_playback ? CALL1(0x5325ed04U)(dispatcher) : 0;
    if(phase==PB_WAIT && time-pb[PB_SINCE]>=PB_TIMEOUT) {
        if(!in_playback && h[GRKIT_HOST_MENU_CONTROLLER/4] && ui_word(h,UI_PARENT)[0]) {
            /* Native admission refused; the original ADJ still owns its view. */
            pb[PB_PHASE]=PB_NONE;
            return 0;
        }
        playback_finish(h,dispatcher,owner,in_playback);
        return 1;
    }
    if(phase==PB_ACTIVE && (!owner || owner!=pb[PB_OWNER])) {
        /* A native mode change (e.g. PLAY/shutter) won. Don't switch it back. */
        ui_close(h);
        return 1;
    }
    ui_word(h,UI_TIMER)[0]=UI_APP_SESSION_TIMER();
    if(!ui_word(h,UI_TIMER)[0]) { playback_finish(h,dispatcher,owner,in_playback); return 1; }
    if(phase==PB_REQUEST) {
        if(!h[GRKIT_HOST_MENU_CONTROLLER/4] || !ui_word(h,UI_PARENT)[0] || in_playback) {
            ui_close(h);
            return 1;
        }
        pb[PB_SINCE]=time; pb[PB_PHASE]=PB_WAIT;
        playback_post(dispatcher,PB_OPEN_EVENT);
        return 1;
    }
    if(!owner) return 1;
    if(phase==PB_WAIT) {
        if(WORD(owner,0)!=PB_SINGLE_VTABLE && WORD(owner,0)!=PB_ERROR_VTABLE) return 1;
        if(pb[PB_OWNER]!=owner) { pb[PB_OWNER]=owner; pb[PB_CANVAS]=0; }
        if(!pb[PB_CANVAS]) { playback_invalidate(owner,0); return 1; }
        pb[PB_PHASE]=PB_ACTIVE;
    }
    if(app_menu_exit_held(h)) { playback_finish(h,dispatcher,owner,1); return 1; }
    if(!playback_invalidate(owner,pb[PB_CANVAS]) || !pb[PB_CANVAS]) {
        pb[PB_CANVAS]=0; pb[PB_SINCE]=time; pb[PB_PHASE]=PB_WAIT;
        return 1;
    }
    services_call1(h,fn,ui_word(h,UI_ARG)[0]);
    return 1;
}

/* The original Draw dispatch owns screen acquisition/release and lifetime.
   Expose this canvas only for the duration of its stock draw call. */
A32_ENTRY void menu_app_gallery_draw(u32 canvas,u32 owner) {
    volatile u32 *h=menu_header();
    volatile u32 *pb=h[GRKIT_HOST_SERVICES/4] ? playback_state(h) : 0;
    if(pb && pb[PB_OWNER]==owner && (pb[PB_PHASE]==PB_WAIT || pb[PB_PHASE]==PB_ACTIVE)) {
        pb[PB_DRAW]=canvas;
        CALL1(PB_CANVAS_DRAW)(canvas);
        pb[PB_DRAW]=0;
    } else CALL1(PB_CANVAS_DRAW)(canvas);
}

A32_ENTRY u32 menu_app_gallery_input(u32 owner,u32 event) {
    volatile u32 *h=menu_header();
    if(!h[GRKIT_HOST_SERVICES/4]) return 0;
    volatile u32 *pb=playback_state(h);
    if(pb[PB_OWNER]!=owner) return 0;
    u32 phase=pb[PB_PHASE], kind=HALF(event,0), action=0;
    if(phase==PB_RETURN) {
        if(grkit_export_app_clock()-pb[PB_SINCE]>=PB_RETURN_TIMEOUT) {
            pb[PB_PHASE]=PB_NONE; pb[PB_OWNER]=0;
            return 0;
        }
        return kind==EV_SWITCH || kind==EV_CONFIRM;
    }
    if((phase!=PB_WAIT && phase!=PB_ACTIVE) || !ui_app_active(h)) return 0;
    switch(kind) {
    case 8: action=GRKIT_APP_OK; break;
    case 9: action=GRKIT_APP_UP; break;
    case 10: action=GRKIT_APP_DOWN; break;
    case 11: action=GRKIT_APP_LEFT; break;
    case 12: action=GRKIT_APP_RIGHT; break;
    case EV_FN: action=GRKIT_APP_FN; break;
    case PB_DISP_SWITCH: action=GRKIT_APP_DISP; break;
    case 36: action=GRKIT_APP_PLUS; break;
    case 37: action=GRKIT_APP_MINUS; break;
    /* SwitchModel emits 31/32 (front) and 33/34 (rear) once per detent.
       ADJ's translated dial actions aren't guaranteed in playback. */
    case 31: case 33: action=GRKIT_APP_VOLUME_UP; break;
    case 32: case 34: action=GRKIT_APP_VOLUME_DOWN; break;
    /* Swallow the gallery actions tied to game keys. The raw switch model
       has already seen the event, so holds, diagonals and MENU still work. */
    case 13: case 14: case 15: case 16:
    case EV_SWITCH: case EV_ADJ_PRESS: case EV_CONFIRM: case EV_FN_ACTION:
    case EV_LEFT: case EV_RIGHT: case EV_UP: case EV_DOWN: case EV_TOUCH:
    case EV_DIAL_UP: case EV_DIAL_DOWN:
        return 1;
    default: return 0; /* Native power, PLAY/shutter, timers and other events. */
    }
    if(phase==PB_ACTIVE && WORD(event,4) && BYTE(WORD(event,4),0)==2U && !WORD(WORD(event,4),4)) {
        u32 fn=ui_word(h,UI_APP_INPUT)[0];
        if(fn) services_call2(h,fn,action,ui_word(h,UI_ARG)[0]);
    }
    return 1;
}
#endif
