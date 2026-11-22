/* SPDX-License-Identifier: MIT */
#ifndef GRKIT_GB_BATTERY_H
#define GRKIT_GB_BATTERY_H

#define SAVE_MAGIC 0x31534247u /* GBS1, little-endian */
#define SAVE_IDLE_TICKS (GRKIT_APP_CLOCK_HZ / 2u)
#define SAVE_RETRY_TICKS (2u * GRKIT_APP_CLOCK_HZ)

struct SaveRecord {
    u32 magic, key, tag, bytes, sequence, reserved[2], crc;
    u8 ram[];
};
_Static_assert(sizeof(struct SaveRecord)==32, "save record header");

static int battery_type(u8 type)
{
    switch (type) {
    case 0x03: case 0x06: case 0x09: case 0x0f: case 0x10: case 0x13: case 0x1b:
        return 1;
    default:
        return 0;
    }
}

/* Cover the sequence and ROM tag as well as the payload; a torn write must
 * not become the newest record just because its header survived. */
static u32 save_crc_update(u32 crc, const u8 *p, size_t count)
{
    while (count--) {
        crc ^= *p++;
        for (u32 bit=0; bit<8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static u32 save_crc(const struct SaveRecord *r, u32 bytes)
{
    u32 crc = save_crc_update(0xffffffffu, (const u8 *)r, sizeof(*r)-sizeof(r->crc));
    return ~save_crc_update(crc, r->ram, bytes);
}

static int save_valid(const struct SaveRecord *r,u32 key,u32 tag,u32 bytes)
{
    return r->magic==SAVE_MAGIC && r->key==key && r->tag==tag && r->bytes==bytes &&
           !r->reserved[0] && !r->reserved[1] && r->crc==save_crc(r,bytes);
}
#endif
