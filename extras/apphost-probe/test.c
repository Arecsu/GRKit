#include <assert.h>
#include "grkit_test.h"
#include "grkit_module.h"

void probe_event(u32 event,u32 handle,u32 value);
void probe_paint(const Surface *s,u32 value);

static void (*send_input)(u32,u32);
static void (*send_tick)(u32), (*send_closed)(u32);
static u32 accept, offers;

u32 ui_app_start(void (*input)(u32,u32),void (*tick)(u32),void (*closed)(u32),u32 arg)
{
    assert(arg==0);
    ++offers;
    if(!accept) return 0;
    send_input=input;
    send_tick=tick;
    send_closed=closed;
    return 1;
}

int main(void)
{
    u16 box[4]={0,0,720,480};
    Surface s=grkit_test_surface(box);
    const u32 dot=0xff83fb4dU, bar=0xffee8e44U;
    probe_event(GRKIT_EVENT_SYSTEM_READY,SETTING_RUN,1);
    probe_event(GRKIT_EVENT_SETTING_CHANGED,SETTING_RUN+1,1);
    assert(offers==0);
    setting_set(SETTING_RUN,1);
    probe_event(GRKIT_EVENT_SETTING_CHANGED,SETTING_RUN,1);
    assert(!setting_get(SETTING_RUN) && offers==1);
    grkit_test_clear();
    probe_paint(&s,1);
    assert(grkit_test_pixel(68,112)==GRKIT_TEST_CLEAR);
    accept=1;
    probe_event(GRKIT_EVENT_SETTING_CHANGED,SETTING_RUN,1);
    probe_paint(&s,1);
    assert(grkit_test_pixel(234,182)==dot && grkit_test_pixel(74,258)==bar);
    assert(grkit_test_pixel(84,258)!=bar && grkit_test_pixel(400,112)==GRKIT_TEST_CLEAR);
    send_input(GRKIT_APP_RIGHT,0);
    send_input(GRKIT_APP_DOWN,0);
    send_input(GRKIT_APP_OK,0);
    send_tick(0);
    probe_paint(&s,1);
    assert(grkit_test_pixel(244,190)==dot && grkit_test_pixel(234,182)!=dot);
    assert(grkit_test_pixel(84,258)==bar && grkit_test_pixel(68,112)==0xffc8bc97U);
    send_closed(0);
    grkit_test_clear();
    probe_paint(&s,1);
    assert(grkit_test_pixel(68,112)==GRKIT_TEST_CLEAR);
    return 0;
}
