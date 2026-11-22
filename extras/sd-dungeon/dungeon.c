#include "grkit.h"
#include "grkit_module.h"

/* An original turn-based dungeon. All camera access goes through the SDK. */
enum { IDLE, FORWARD, TURN_LEFT, TURN_RIGHT, BACK, PULSE, RESTART };
enum { MAP_W = 11, MAP_H = 9 };
enum {
    KEY = 1U << 10, OPEN = 1U << 11, GUARD_A = 1U << 12, GUARD_B = 1U << 13,
    SHIELD = 1U << 14, FLASH = 1U << 16, BLOCKED = 1U << 17,
    INITIAL = 1U | (1U << 4) | 3U * SHIELD | GUARD_A | GUARD_B
};

static const char map[MAP_H][MAP_W + 1] = {
    "###########",
    "#...G.#..E#",
    "#.###.#.#.#",
    "#...#...#.#",
    "###.#####.#",
    "#...g.....#",
    "#.#######.#",
    "#..K......#",
    "###########"
};
static const s32 dx[4] = {1, 0, -1, 0}, dy[4] = {0, 1, 0, -1};
/* One aligned word is published by the App task. The painter takes a single
   snapshot; it never mutates game state, even in the ADJ preview. */
static u32 game = INITIAL;

static char cell(s32 x, s32 y)
{
    if ((u32)x >= MAP_W || (u32)y >= MAP_H) return '#';
    return map[y][x];
}

static u32 guard(u32 state, char tile)
{
    if (tile == 'G') return state & GUARD_A;
    if (tile == 'g') return state & GUARD_B;
    return 0;
}

static u32 shields(u32 state) { return (state >> 14) & 3U; }

static u32 turn(u32 state, u32 action)
{
    if (action == RESTART) return INITIAL;
    if (!shields(state) || (state & OPEN)) return state;
    s32 x = (s32)(state & 15), y = (s32)((state >> 4) & 15);
    u32 dir = (state >> 8) & 3U;
    state &= ~(FLASH | BLOCKED);
    if (action == TURN_LEFT || action == TURN_RIGHT) {
        dir = (dir + (action == TURN_LEFT ? 3U : 1U)) & 3U;
        return (state & ~(3U << 8)) | (dir << 8);
    }
    if (action == PULSE) {
        for (u32 i = 0; i < MAP_W; ++i) {
            x += dx[dir];
            y += dy[dir];
            char tile = cell(x, y);
            if (tile == '#' || tile == 'E') break;
            u32 target = guard(state, tile);
            if (target) return (state & ~target) | FLASH;
        }
        return state | FLASH;
    }
    if (action == FORWARD || action == BACK) {
        s32 sign = action == FORWARD ? 1 : -1;
        x += sign * dx[dir];
        y += sign * dy[dir];
        char tile = cell(x, y);
        if (tile == '#' || (tile == 'E' && !(state & KEY))) return state | BLOCKED;
        if (guard(state, tile)) return (state - SHIELD) | BLOCKED;
        state = (state & ~255U) | (u32)x | ((u32)y << 4);
        if (tile == 'K') state |= KEY;
        if (tile == 'E') state |= OPEN;
    }
    return state;
}

#define TEXT(name, literal) \
    static const u16 name##_str[] = u##literal; \
    static const u16 *const name[GRKIT_LANGUAGES] = { \
        name##_str, name##_str, name##_str, name##_str, name##_str }
TEXT(playing, "SD Dungeon");

void dungeon_event(u32 event, u32 handle, u32 action)
{
    if (event != GRKIT_EVENT_SETTING_CHANGED || handle != SETTING_ACTION ||
        !action || action > RESTART) return;
    u32 state = __atomic_load_n(&game, __ATOMIC_RELAXED);
    __atomic_store_n(&game, turn(state, action), __ATOMIC_RELAXED);
    /* Reset to idle so OK on the same row fires again. A brief SDK toast
       keeps ADJ on the command page and its dismissal repaints the canvas.
       If ADJ has already closed, the SDK declines to show the toast. */
    setting_set(SETTING_ACTION, IDLE);
    ui_toast(playing, 100);
}

#define RGB(r,g,b) (0xff000000U | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))
enum { X = 30, Y = 62, UNIT = 4, COLS = 132, ROWS = 64, W = COLS * UNIT, H = ROWS * UNIT };

static void rect(const Surface *s, u32 x, u32 y, u32 w, u32 h, u32 color)
{
    for (u32 j = y; j < y + h; ++j)
        for (u32 i = x; i < x + w; ++i) SURFACE_PIXEL(s, i, j) = color;
}

/* Project one column. Depth advances by a fixed amount along the view
   direction, so the projection has no cosine/fisheye correction. */
static void column(const Surface *s, u32 state, u32 col)
{
    u32 dir = (state >> 8) & 3;
    s32 side = ((s32)col - COLS / 2) / 6;
    s32 sx = 16 * dx[dir] - dy[dir] * side;
    s32 sy = 16 * dy[dir] + dx[dir] * side;
    s32 x = (s32)((state & 15U) * 256U + 128U);
    s32 y = (s32)(((state >> 4) & 15U) * 256U + 128U);
    u32 offset = 0, sprite_offset = 0, depth, sprite_depth = 0;
    char wall = '#', sprite = 0;
    for (depth = 1; depth <= 176; ++depth) {
        s32 tx = x >> 8, ty = y >> 8;
        x += sx;
        y += sy;
        char tile = cell(x >> 8, y >> 8);
        if (tile == '#' || tile == 'E') {
            wall = tile;
            offset = (u32)((x >> 8) != tx || (y >> 8) == ty ? y : x) & 255U;
            break;
        }
        if (!sprite_depth && (guard(state, tile) || (tile == 'K' && !(state & KEY)))) {
            u32 ax = (u32)x & 255U, ay = (u32)y & 255U;
            if (ax >= 65 && ax <= 191 && ay >= 65 && ay <= 191) {
                sprite_depth = depth;
                sprite_offset = dx[dir] ? ay : ax;
                sprite = tile;
            }
        }
    }
    u32 half = divide(256, depth);
    u32 sprite_half = sprite_depth ? divide(sprite == 'K' ? 104 : 164, sprite_depth) : 0;
    for (u32 row = 0; row < ROWS; ++row) {
        u32 mid = ROWS / 2, floor = row >= mid, dist = floor ? row - mid : mid - row;
        u32 color;
        if (dist <= half) {
            u32 shade = depth < 60 ? 69U - depth : 9U;
            u32 brick = (offset + (row & 8U) * 8U) & 63U;
            u32 seam = ((row & 7U) == 0 || brick < 4U) ? 0U : 18U;
            if (wall == 'E') color = state & KEY ? RGB(17, 73 + shade, 45) : RGB(77 + shade, 20, 15);
            else color = RGB(shade + seam + 15, shade / 2 + seam + 15, shade / 3 + seam + 19);
        } else if (floor) {
            u32 grain = (((col * 23U) ^ (row * 61U)) & 7U) + dist;
            color = RGB(13 + grain, 10 + grain / 2, 13 + grain / 2);
        } else color = RGB(16 + dist / 2, 13 + dist / 2, 25 + dist);
        if (sprite_half && dist <= sprite_half) {
            if (sprite == 'K') color = RGB(240, 184, 45);
            else if (row == mid - sprite_half / 3 && (sprite_offset & 16U)) color = RGB(255, 222, 120);
            else color = RGB(180, 36, 49);
        }
        rect(s, X + col * UNIT, Y + row * UNIT, UNIT, UNIT, color);
    }
}

/* Tiny block lettering for the HUD. Each byte is a five-pixel row. */
static const struct { char letter; u8 dots[7]; } font[] = {
    {'A', {14,17,17,31,17,17,17}}, {'B', {30,17,17,30,17,17,30}},
    {'C', {14,17,16,16,16,17,14}}, {'D', {30,17,17,17,17,17,30}},
    {'E', {31,16,16,30,16,16,31}}, {'F', {31,16,16,30,16,16,16}},
    {'G', {14,17,16,23,17,17,15}}, {'H', {17,17,17,31,17,17,17}},
    {'I', {31,4,4,4,4,4,31}},      {'K', {17,18,20,24,20,18,17}},
    {'L', {16,16,16,16,16,16,31}}, {'N', {17,25,21,19,17,17,17}},
    {'O', {14,17,17,17,17,17,14}}, {'P', {30,17,17,30,16,16,16}},
    {'R', {30,17,17,30,20,18,17}}, {'S', {15,16,16,14,1,1,30}},
    {'T', {31,4,4,4,4,4,4}},      {'U', {17,17,17,17,17,17,14}},
    {'W', {17,17,17,21,21,21,10}}, {'X', {17,17,10,4,10,17,17}},
    {'Y', {17,17,10,4,4,4,4}}
};

static void text(const Surface *s, u32 x, u32 y, const char *label, u32 color)
{
    for (; *label; ++label, x += 18) {
        for (u32 i = 0; i < sizeof font / sizeof font[0]; ++i) {
            if (font[i].letter != *label) continue;
            for (u32 row = 0; row < 7; ++row)
                for (u32 col = 0; col < 5; ++col)
                    if (font[i].dots[row] & (16U >> col))
                        rect(s, x + col * 3, y + row * 3, 3, 3, color);
            break;
        }
    }
}

static void hud(const Surface *s, u32 state)
{
    const u32 top = Y + H, gold = RGB(255, 191, 80), white = RGB(231, 220, 204);
    const char *line = state & OPEN ? "EXIT CLEAR" : !shields(state) ? "RESTART" :
        state & BLOCKED ? "BLOCKED" : state & KEY ? "FIND EXIT" : "FIND KEY";
    rect(s, X, top, W, 58, RGB(21, 17, 22));
    text(s, X + 16, top + 18, line, state & OPEN ? RGB(107, 232, 161) : white);
    for (u32 i = 0; i < 3; ++i)
        rect(s, X + 258 + i * 25, top + 20, 19, 16, i < shields(state) ? gold : RGB(57, 45, 51));
    for (u32 y = 0; y < MAP_H; ++y) {
        for (u32 x = 0; x < MAP_W; ++x) {
            char tile = map[y][x];
            u32 color = RGB(48, 39, 50);
            if (tile == '#') color = RGB(95, 81, 95);
            if (guard(state, tile)) color = RGB(190, 45, 60);
            if (tile == 'E' || (tile == 'K' && !(state & KEY))) color = gold;
            if (x == (state & 15U) && y == ((state >> 4) & 15U)) color = white;
            rect(s, X + W - 78 + x * 6, top + 2 + y * 6, 5, 5, color);
        }
    }
}

void dungeon_paint(const Surface *s, u32 value)
{
    if (!value || value > RESTART || s->stride < X + W) return;
    u32 state = __atomic_load_n(&game, __ATOMIC_RELAXED);
    for (u32 x = 0; x < COLS; ++x) column(s, state, x);
    u32 ink = state & FLASH ? RGB(255, 210, 96) : RGB(200, 178, 166);
    rect(s, X + W / 2 - 7, Y + H / 2 - 1, 14, 2, ink);
    rect(s, X + W / 2 - 1, Y + H / 2 - 7, 2, 14, ink);
    hud(s, state);
}
