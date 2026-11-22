#include <assert.h>
#include "grkit_test.h"
#include "grkit_module.h"

void dungeon_event(u32 event, u32 handle, u32 action);
void dungeon_paint(const Surface *s, u32 value);

enum { FORWARD = 1, LEFT, RIGHT, BACK, PULSE, RESTART };
#define WHITE 0xffccdce7U
#define GOLD 0xff50bfffU
#define RED 0xff3c2dbeU
#define GREEN 0xffa1e86bU

static Surface surface;

static void command(u32 action)
{
    setting_set(SETTING_ACTION, action);
    dungeon_event(GRKIT_EVENT_SETTING_CHANGED, SETTING_ACTION, action);
    assert(setting_get(SETTING_ACTION) == 0);
}

static void repeat(u32 action, u32 count)
{
    while (count--) command(action);
}

/* Minimap origin and sample coordinates. */
static u32 tile_color(u32 x, u32 y) { return grkit_test_pixel(480 + x * 6, 320 + y * 6); }

int main(void)
{
    const u16 box[4] = {0, 0, 720, 480};
    surface = grkit_test_surface(box);
    grkit_test_clear();
    dungeon_paint(&surface, 0);
    assert(grkit_test_pixel(31, 63) == GRKIT_TEST_CLEAR);
    dungeon_paint(&surface, FORWARD);
    assert(tile_color(1, 1) == WHITE);
    assert(tile_color(4, 1) == RED);
    assert(tile_color(3, 7) == GOLD);
    assert(grkit_test_pixel(29, 62) == GRKIT_TEST_CLEAR);
    assert(grkit_test_pixel(558, 62) == GRKIT_TEST_CLEAR);
    assert(grkit_test_pixel(30, 376) == GRKIT_TEST_CLEAR);

    dungeon_event(GRKIT_EVENT_SYSTEM_READY, SETTING_ACTION, FORWARD);
    dungeon_event(GRKIT_EVENT_SETTING_CHANGED, SETTING_ACTION + 1, FORWARD);
    dungeon_event(GRKIT_EVENT_SETTING_CHANGED, SETTING_ACTION, 7);
    assert(grkit_test_ui_calls == 0);
    grkit_test_ui_shows = 0;
    command(BACK); /* Wall; still recoverable without ADJ services. */
    grkit_test_ui_shows = 1;
    repeat(FORWARD, 5); /* Two spaces, then three attempts to enter a guard. */
    dungeon_paint(&surface, FORWARD);
    assert(tile_color(3, 1) == WHITE);
    assert(grkit_test_pixel(288, 338) != GOLD);
    command(PULSE); /* At zero shields only Restart works. */
    dungeon_paint(&surface, PULSE);
    assert(tile_color(4, 1) == RED);
    command(RESTART);
    command(PULSE);
    dungeon_paint(&surface, PULSE);
    assert(tile_color(4, 1) != RED);
    assert(grkit_test_pixel(292, 189) == 0xff60d2ffU);
    assert(grkit_test_ui_calls > 0);

    command(RESTART);
    command(RIGHT);
    repeat(FORWARD, 2);
    command(LEFT);
    repeat(FORWARD, 2);
    command(RIGHT);
    repeat(FORWARD, 2); /* (3, 5) */
    command(LEFT);
    command(PULSE);
    repeat(FORWARD, 6);
    command(LEFT);
    repeat(FORWARD, 4); /* Still outside exit without key. */
    dungeon_paint(&surface, FORWARD);
    assert(tile_color(9, 2) == WHITE);
    assert(tile_color(9, 1) == GOLD);
    repeat(BACK, 5);
    command(LEFT);
    repeat(FORWARD, 6); /* Key at (3, 7). */
    dungeon_paint(&surface, FORWARD);
    assert(tile_color(3, 7) == WHITE);
    repeat(BACK, 6);
    command(RIGHT);
    repeat(FORWARD, 6);
    dungeon_paint(&surface, FORWARD);
    assert(tile_color(9, 1) == WHITE);
    assert(grkit_test_pixel(46, 336) == GREEN);
    command(BACK);
    dungeon_paint(&surface, BACK);
    assert(tile_color(9, 1) == WHITE);
    command(RESTART);
    dungeon_paint(&surface, RESTART);
    assert(tile_color(1, 1) == WHITE);
    assert(tile_color(4, 1) == RED);
    assert(tile_color(3, 7) == GOLD);
    return 0;
}
