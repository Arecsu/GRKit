/* Exercise the production gallery App-task state machine with mock firmware calls. */
#include <assert.h>
#include <stdint.h>
#include "sdk/grkit_app.h"
#include "abi.h"
#include "playback_state.h"
typedef uint32_t u32;
enum { UI_MODE, UI_TIMER=4, UI_PARENT=8, UI_VALUE=12, UI_CHANGED=16,
       UI_ARG=20, UI_SIZE=24, UI_APP_SESSION=8 };
static u32 header[1024], pb[PB_WORDS], ui[UI_SIZE/4], now, mode, current_owner;
static u32 posts, last_post, ticks, closes, dirty, last_action, draw_count;
static u32 switch_words[256], owner_words[100], canvas_words[64], event_words[3], arg_words[2];
static uint16_t event_kind;
enum { DISP=1, ADJ=4, OWNER=8, CANVAS=12, SWITCHES=16, EVENT=20, ARG=24 };
static u32 *mock_at(u32 address) {
    switch(address) {
    case OWNER: return owner_words;
    case CANVAS: return canvas_words;
    case SWITCHES: return switch_words;
    case EVENT: return event_words;
    case ARG: return arg_words;
    }
    assert(0); return 0;
}
#define WORD(a,i) (mock_at(a)[(i)/4])
static uint16_t *mock_half(u32 a,u32 i) { assert(a==EVENT && i==0); return &event_kind; }
#define HALF(a,i) (*mock_half(a,i))
#define BYTE(a,i) (((unsigned char *)mock_at(a))[(i)])
#define DIAL_SWITCHES SWITCHES
#define DIAL_SWITCH_STATES 0x114U
#define EV_SWITCH 5U
#define EV_FN 0x1bU
#define EV_ADJ_PRESS 0x23U
#define EV_TOUCH 0x31U
#define EV_LEFT 0xd4U
#define EV_RIGHT 0xd5U
#define EV_UP 0xd6U
#define EV_DOWN 0xd7U
#define EV_DIAL_UP 0xdaU
#define EV_DIAL_DOWN 0xdbU
#define EV_CONFIRM 0xe0U
#define EV_FN_ACTION 0x187U
#define UI_APP_TICK UI_VALUE
#define UI_APP_INPUT UI_CHANGED
#define UI_APP_REDRAW(c) (assert(c==CANVAS),++dirty)
#define UI_APP_SESSION_TIMER() 9U
#define A32_ENTRY
static volatile u32 *menu_header(void) { return header; }
static volatile u32 *playback_state(volatile u32 *h) { assert(h==header); return pb; }
static volatile u32 *ui_word(volatile u32 *h,u32 offset) { assert(h==header); return ui+offset/4; }
static u32 ui_app_active(volatile u32 *h) { return ui_word(h,UI_MODE)[0]==UI_APP_SESSION; }
static void ui_close(volatile u32 *h) {
    assert(ui_app_active(h));
    ++closes; ui[UI_MODE/4]=ui[UI_TIMER/4]=0;
    for(u32 i=0;i<PB_WORDS;++i) pb[i]=0;
}
static int services_suspended(volatile u32 *h,u32 fn) { assert(h==header && fn==1); return 0; }
static void services_call1(volatile u32 *h,u32 fn,u32 arg) { assert(h==header && fn==1 && !arg); ++ticks; }
static void services_call2(volatile u32 *h,u32 fn,u32 action,u32 arg) { assert(h==header && fn==2 && !arg); last_action=action; }
static u32 context(void) { return 2; }
static u32 native_model(u32 a) { assert(a==2); return DISP; }
static u32 native_id(u32 a) { assert(a==DISP); return mode; }
static u32 native_owner(u32 a) { assert(a==DISP); return current_owner; }
static u32 native_draw(u32 a) {
    assert(a==CANVAS);
    if(pb[PB_DRAW]==a) { ++draw_count; pb[PB_CANVAS]=a; } /* valid bitmap */
    return 0;
}
static void native_post(u32 a,u32 e,u32 p,u32 f) { assert(a==DISP && !p && !f); ++posts; last_post=e; }
#define CALL0(a) (assert((a)==0x53240cacU),context)
#define CALL1(a) ((a)==0x53240e20U ? native_model : (a)==0x5325eec0U ? native_id : (a)==0x5325ed04U ? native_owner : native_draw)
#define CALL4(a) (assert((a)==0x5325eb24U),native_post)
u32 grkit_export_app_clock(void) { return now; }
#include "app_playback.h"

static void start(void) {
    header[GRKIT_HOST_SERVICES/4]=1;
    header[GRKIT_HOST_MODULE_PAGE_COUNT/4]=1;
    header[GRKIT_HOST_MODULE_PAGES/4+1]=251;
    header[GRKIT_HOST_MENU_CONTROLLER/4]=ADJ;
    ui[UI_MODE/4]=UI_APP_SESSION; ui[UI_PARENT/4]=CANVAS; ui[UI_APP_INPUT/4]=2;
    mode=0x08000000; current_owner=0;
    playback_offer(header);
}

int main(void) {
    start();
    assert(pb[PB_PHASE]==PB_REQUEST && pb[PB_SETTING]==251 && !posts);
    now=0xdead0000;
    assert(playback_tick(header,1) && pb[PB_PHASE]==PB_WAIT && last_post==PB_OPEN_EVENT && !ticks);
    mode=PB_MODE|1; current_owner=OWNER;
    header[GRKIT_HOST_MENU_CONTROLLER/4]=ui[UI_PARENT/4]=0;
    WORD(OWNER,0)=PB_SINGLE_VTABLE;
    WORD(OWNER,4+0x30)=CANVAS; /* Not the first registered canvas. */
    WORD(CANVAS,0x28)=720; WORD(CANVAS,0x2c)=480; BYTE(CANVAS,0x9e)=1;
    assert(playback_tick(header,1) && dirty==1 && !ticks && pb[PB_OWNER]==OWNER);
    menu_app_gallery_draw(CANVAS,ADJ);
    assert(!draw_count && !pb[PB_CANVAS]);
    menu_app_gallery_draw(CANVAS,OWNER);
    assert(draw_count==1 && pb[PB_CANVAS]==CANVAS && !pb[PB_DRAW]);
    assert(playback_tick(header,1) && pb[PB_PHASE]==PB_ACTIVE && ticks==1);

    WORD(EVENT,4)=ARG; BYTE(ARG,0)=2;
    HALF(EVENT,0)=8;
    assert(menu_app_gallery_input(OWNER,EVENT) && last_action==GRKIT_APP_OK);
    for(u32 id=31;id<=34;++id) {
        HALF(EVENT,0)=id;
        assert(menu_app_gallery_input(OWNER,EVENT));
        assert(last_action==(id&1U ? GRKIT_APP_VOLUME_UP : GRKIT_APP_VOLUME_DOWN));
    }
    HALF(EVENT,0)=EV_DIAL_UP;
    assert(menu_app_gallery_input(OWNER,EVENT) && last_action==GRKIT_APP_VOLUME_DOWN);
    HALF(EVENT,0)=29; assert(!menu_app_gallery_input(OWNER,EVENT)); /* PLAY stays stock. */
    HALF(EVENT,0)=EV_SWITCH; assert(menu_app_gallery_input(OWNER,EVENT));
    HALF(EVENT,0)=EV_CONFIRM; assert(menu_app_gallery_input(OWNER,EVENT));

    /* A short tap never exits. A real hold exits (including clock wrap). */
    BYTE(SWITCHES,DIAL_SWITCH_STATES+5*8)=2; playback_tick(header,1);
    now+=APP_MENU_HOLD_TICKS-1; playback_tick(header,1);
    BYTE(SWITCHES,DIAL_SWITCH_STATES+5*8)=1; playback_tick(header,1);
    assert(!closes);
    BYTE(SWITCHES,DIAL_SWITCH_STATES+5*8)=2; now=0xff000000U; playback_tick(header,1);
    now+=APP_MENU_HOLD_TICKS; playback_tick(header,1);
    assert(closes==1 && pb[PB_PHASE]==PB_RETURN && last_post==PB_SHOOT_EVENT);
    assert(menu_app_gallery_input(OWNER,EVENT));
    now+=PB_RETURN_TIMEOUT;
    assert(!menu_app_gallery_input(OWNER,EVENT));

    BYTE(SWITCHES,DIAL_SWITCH_STATES+5*8)=1;
    start(); playback_tick(header,1); now+=PB_TIMEOUT;
    assert(!playback_tick(header,1) && ui_app_active(header) && pb[PB_PHASE]==PB_NONE);
    ui_close(header);
    start(); playback_tick(header,1);
    mode=PB_MODE|1; current_owner=OWNER; now+=PB_TIMEOUT;
    assert(playback_tick(header,1) && !ui_app_active(header) && last_post==PB_SHOOT_EVENT);
    BYTE(SWITCHES,DIAL_SWITCH_STATES+4*8)=2;
    start(); assert(pb[PB_PHASE]==PB_NONE && !playback_tick(header,1));
    return 0;
}
