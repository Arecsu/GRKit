/* Resolves the relocation tables of a generated installer header against an
   RTOS image file, then prints "ok" or "failed", after a failure the points
   that it drops, each failure, and each symbol as "symbol <pinned>
   <resolved>". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
struct patch { u32 address, size, kind; const u8 *before; u8 *after; };
struct guard { u32 address, size; const u8 *bytes; };
#include "relocation.h"
#include "module_payload.h"
#ifdef GRMOD_PROBE_OCCUPIED_END
#include "install_digest.h"
#endif

static u8 *image;
static long image_size;
static u32 read_word(u32 address)
{
    u32 value = 0xffffffffU;
    if (address >= RELOCATION_RTOS_BASE && address - RELOCATION_RTOS_BASE + 4 <= (u32)image_size)
        memcpy(&value, image + (address - RELOCATION_RTOS_BASE), 4);
    return value;
}

int main(int argc, char **argv)
{
    FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
    if (!file || fseek(file, 0, SEEK_END) || (image_size = ftell(file)) <= 0) return 2;
    rewind(file);
    image = malloc((size_t)image_size);
    if (!image || fread(image, 1, (size_t)image_size, file) != (size_t)image_size) return 2;
    fclose(file);
    static u32 window_at[RELOCATION_WINDOW_COUNT];
    static struct relocation_state state;
    state.read = read_word;
    state.window_at = window_at;
    state.symbol_at = relocated;
#ifdef GRMOD_PROBE_OCCUPIED_END
    const u32 length = GRMOD_PROBE_OCCUPIED_END - RELOCATION_RTOS_BASE;
    if ((unsigned long)image_size < length) { puts("rejected: truncated image"); return 3; }
    u32 digest[8];
    digest_sha256(image, length, digest);
    if (memcmp(digest, grmod_probe_sha256, sizeof digest)) { puts("rejected: image digest"); return 3; }
    state.occupied_end = GRMOD_PROBE_OCCUPIED_END;
#endif
    int ok = relocation_resolve(&relocation_tables, &state);
#ifdef GRMOD_PROBE_OCCUPIED_END
    for (u32 i = 0; ok && i < RELOCATION_SYMBOL_COUNT; ++i)
        if (relocated[i] != relocation_symbols[i]) { puts("rejected: moved symbol"); return 3; }
    for (u32 i = 0; ok && i < PATCH_COUNT; ++i) {
        u32 address = patches[i].address;
        if (patches[i].kind) {
            if (address < state.tail || patches[i].size > RELOCATION_DATA_START - address) return 4;
        } else {
            if (address < RELOCATION_RTOS_BASE || address >= state.image_end ||
                patches[i].size > state.image_end - address ||
                memcmp(image + address - RELOCATION_RTOS_BASE, patches[i].before, patches[i].size)) return 4;
        }
    }
#endif
    printf("%s %#x\n", ok ? "ok" : "failed", state.tail);
    /* The extension points that a failed resolve drops, or "needed" when a
       symbol that each install needs did not resolve (installer.c). */
    u32 dropped;
    if (!ok) {
        if (relocation_dropped(&relocation_tables, &state, symbol_points, &dropped)) printf("dropped %#x\n", dropped);
        else printf("dropped needed\n");
    }
    for (u32 i = 0; i < state.failures && i < RELOCATION_REPORT; ++i)
        printf("failure %u %u %#x %#x\n", state.failure[i].reason, state.failure[i].index,
               state.failure[i].address, state.failure[i].count);
    for (u32 i = 0; i < RELOCATION_SYMBOL_COUNT; ++i)
        printf("symbol %#x %#x\n", relocation_symbols[i], relocated[i]);
    return 0;
}
