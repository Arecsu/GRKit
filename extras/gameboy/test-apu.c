/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
typedef uint8_t u8;
#include "dmg-audio.h"

static struct DmgAudio fresh(void)
{
    return (struct DmgAudio){.level=2,.sample_left=GB_CPU_RATE/GB_AUDIO_RATE,
                            .sample_fraction=GB_CPU_RATE%GB_AUDIO_RATE};
}

static void tone(struct DmgAudio *a)
{
    dmg_write(a,0xff26,0x80);
    dmg_write(a,0xff24,0x77);
    dmg_write(a,0xff25,0x20);
    dmg_write(a,0xff16,0x80);
    dmg_write(a,0xff17,0xf0);
    dmg_write(a,0xff18,0);
    dmg_write(a,0xff19,0x87);
}

int main(void)
{
    struct DmgAudio a=fresh(), b=fresh();
    assert(dmg_read(&a,0xff26)==0x70);
    dmg_write(&a,0xff12,0xfe);
    assert(dmg_read(&a,0xff12)==0); /* DAC register is locked while off. */
    tone(&a); tone(&b);
    assert(dmg_read(&a,0xff26)==0xf2);
    dmg_render(&a,200000);
    for (u32 i=0;i<50000;++i) dmg_render(&b,4);
    assert(a.count==1 && memcmp(a.pcm,b.pcm,sizeof a.pcm)==0);
    int varied=0;
    for (u32 i=0;i<1024;i+=2) { assert(!a.pcm[0][i+1]); varied|=a.pcm[0][i]!=a.pcm[0][0]; }
    assert(varied);

    a=fresh();
    dmg_render(&a,GB_CPU_RATE);
    assert(a.count==GB_AUDIO_BLOCKS-1u && a.frames==GB_AUDIO_RATE%GB_AUDIO_FRAMES);
    assert(a.sample_left==GB_CPU_RATE/GB_AUDIO_RATE && !a.div);

    a=fresh(); tone(&a);
    dmg_write(&a,0xff16,0xbf); /* length = 1 */
    dmg_write(&a,0xff19,0x47); /* enable length clock */
    dmg_render(&a,4095); dmg_div_reset(&a);
    assert(dmg_read(&a,0xff26)==0xf2); /* reset from bit 12 low */
    dmg_render(&a,4096); dmg_div_reset(&a);
    assert(dmg_read(&a,0xff26)==0xf0); /* falling edge clocks length */
    dmg_write(&a,0xff12,0xf0);
    dmg_write(&a,0xff10,0x11);
    dmg_write(&a,0xff13,0xff);
    dmg_write(&a,0xff14,0x87); /* immediate sweep overflow */
    assert(dmg_read(&a,0xff26)==0xf0);
    dmg_write(&a,0xff30,0xab);
    dmg_write(&a,0xff26,0);
    assert(dmg_read(&a,0xff30)==0xab && dmg_read(&a,0xff26)==0x70);
    return 0;
}
