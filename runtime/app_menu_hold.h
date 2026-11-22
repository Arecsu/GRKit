#ifndef GRKIT_APP_MENU_HOLD_H
#define GRKIT_APP_MENU_HOLD_H

/* Poll the physical switch using the wrapping app clock. Require an up
   sample after launch, then half a second of uninterrupted down samples. */
#define APP_MENU_HOLD_TICKS (GRKIT_APP_CLOCK_HZ / 2U)
static inline unsigned app_menu_hold(volatile unsigned *state,volatile unsigned *start,
                                     unsigned now,unsigned down) {
    if(!down) { *state=1; return 0; }
    if(*state==1) { *state=2; *start=now; }
    return *state==2 && now-*start>=APP_MENU_HOLD_TICKS;
}
#endif
