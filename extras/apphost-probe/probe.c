#include "grkit.h"
#include "grkit_module.h"

#define ACTIVE (1U << 31)
#define INVERT (1U << 30)
#define X_MASK 31U
#define Y_MASK (15U << 5)
#define PHASE_MASK (31U << 9)
static u32 frame;

static void input(u32 action,u32 arg)
{
    (void)arg;
    u32 state=__atomic_load_n(&frame,__ATOMIC_RELAXED);
    u32 x=state & X_MASK, y=(state & Y_MASK) >> 5;
    if(action==GRKIT_APP_LEFT) x=(x+31U) & 31U;
    if(action==GRKIT_APP_RIGHT) x=(x+1U) & 31U;
    if(action==GRKIT_APP_UP) y=(y+15U) & 15U;
    if(action==GRKIT_APP_DOWN) y=(y+1U) & 15U;
    if(action==GRKIT_APP_OK) state^=INVERT;
    __atomic_store_n(&frame,(state & ~(X_MASK | Y_MASK)) | x | (y << 5),__ATOMIC_RELAXED);
}

static void tick(u32 arg)
{
    (void)arg;
    u32 state=__atomic_load_n(&frame,__ATOMIC_RELAXED);
    __atomic_store_n(&frame,(state & ~PHASE_MASK) | ((state+(1U << 9)) & PHASE_MASK),__ATOMIC_RELAXED);
}

static void closed(u32 arg)
{
    (void)arg;
    __atomic_store_n(&frame,0,__ATOMIC_RELAXED);
}

void probe_event(u32 event,u32 handle,u32 value)
{
    if(event!=GRKIT_EVENT_SETTING_CHANGED || handle!=SETTING_RUN || value!=1) return;
    setting_set(SETTING_RUN,0);
    if(ui_app_start(input,tick,closed,0))
        __atomic_store_n(&frame,ACTIVE | 16U | (8U << 5),__ATOMIC_RELAXED);
}

static void rect(const Surface *s,u32 x,u32 y,u32 w,u32 h,u32 color)
{
    for(u32 j=y;j<y+h;++j)
        for(u32 i=x;i<x+w;++i) SURFACE_PIXEL(s,i,j)=color;
}

void probe_paint(const Surface *s,u32 value)
{
    u32 state=__atomic_load_n(&frame,__ATOMIC_RELAXED);
    if(!value || !(state & ACTIVE) || s->stride<400U) return;
    /* Deliberately leave native ADJ chrome alone. Animation and input are
       visible within this small panel; no writes outside the layer buffer. */
    u32 panel=state & INVERT ? 0xffc8bc97U : 0xff2b2631U;
    rect(s,68,112,332,166,panel);
    rect(s,74U+10U*(state & X_MASK),118U+8U*((state & Y_MASK)>>5),8,6,0xff83fb4dU);
    rect(s,74,258,10U+10U*((state & PHASE_MASK)>>9),9,0xffee8e44U);
}
