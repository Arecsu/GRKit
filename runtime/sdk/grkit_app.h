#ifndef GRKIT_APP_H
#define GRKIT_APP_H

/* Logical ADJ actions, not physical key edges. MENU is reserved for exit. */
#define GRKIT_APP_UP 1U
#define GRKIT_APP_DOWN 2U
#define GRKIT_APP_LEFT 3U
#define GRKIT_APP_RIGHT 4U
#define GRKIT_APP_OK 5U
#define GRKIT_APP_FN 6U
#define GRKIT_APP_VOLUME_UP 7U
#define GRKIT_APP_VOLUME_DOWN 8U
#define GRKIT_APP_ADJ 9U
#define GRKIT_APP_DISP 10U
#define GRKIT_APP_PLUS 11U
#define GRKIT_APP_MINUS 12U
#define GRKIT_APP_TICK_MS 25U
/* Low word of the camera's 40 MHz monotonic counter; subtraction wraps. */
#define GRKIT_APP_CLOCK_HZ 40000000U

/* WAV submission result, not a guarantee of audible speaker output. */
#define GRKIT_APP_AUDIO_STARTED 1U
#define GRKIT_APP_AUDIO_BAD_CLIP 2U
#define GRKIT_APP_AUDIO_NO_PLAYER 3U
#define GRKIT_APP_AUDIO_BUSY 4U
#define GRKIT_APP_AUDIO_NOT_STARTED 5U
#define GRKIT_APP_AUDIO_CAMERA_MUTED 6U

#endif
