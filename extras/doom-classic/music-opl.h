/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef GRKIT_DOOM_OPL_MUSIC_H
#define GRKIT_DOOM_OPL_MUSIC_H
#define MUSIC_RATE 11025u
#define CHIP_DIV (72u * MUSIC_RATE)
#define CHIP_CLOCK 3579545u
extern const unsigned doom_opl_tracks[];
extern const unsigned char doom_opl_tracks_end[];
void doom_opl_reset(void);
void doom_opl_write(unsigned reg,unsigned val);
int doom_opl_step(void);
static unsigned opl_phase, opl_pos, opl_size, opl_delay;
static unsigned char opl_score[160u*1024u];

/* Raw LZ4 blocks are generated offline. No storage reads, heap allocations,
   or partially decoded tracks can escape into the audio callback. */
static int opl_decode(const unsigned char *in,unsigned bytes,unsigned expected)
{
    unsigned src=0,dst=0;
    while(src<bytes) {
        unsigned token=in[src++], len=token>>4;
        if(len==15u) {
            unsigned carry;
            do { if(src>=bytes) return 0; carry=in[src++]; len+=carry; } while(carry==255u);
        }
        if(len>bytes-src || len>expected-dst) return 0;
        for(unsigned i=0;i<len;++i) opl_score[dst++]=in[src++];
        if(src==bytes) return dst==expected;
        if(bytes-src<2u) return 0;
        unsigned offset=in[src]+(in[src+1]<<8);
        src+=2; len=token&15u;
        if(len==15u) {
            unsigned carry;
            do { if(src>=bytes) return 0; carry=in[src++]; len+=carry; } while(carry==255u);
        }
        len+=4u;
        if(!offset || offset>dst || len>expected-dst) return 0;
        for(unsigned i=0;i<len;++i) { opl_score[dst]=opl_score[dst-offset]; ++dst; }
    }
    return 0;
}
static void opl_load(const unsigned char *lump,unsigned bytes)
{
    opl_size=opl_pos=opl_delay=opl_phase=0;
    if(!lump || bytes<16u || bytes>65535u) return;
    unsigned tag=2166136261u;
    for(unsigned i=0;i<bytes;++i) tag=(tag^lump[i])*16777619u;
    unsigned count=doom_opl_tracks[0];
    if(count!=13u) return;
    const unsigned *d=doom_opl_tracks+1;
    const unsigned char *blob=(const unsigned char *)(d+count*4u);
    unsigned limit=(unsigned)((unsigned long)doom_opl_tracks_end-(unsigned long)blob);
    for(unsigned i=0;i<count;++i,d+=4) {
        if(d[0]!=tag || !d[3] || d[3]>sizeof opl_score || d[1]>limit || d[2]>limit-d[1]) continue;
        if(opl_decode(blob+d[1],d[2],d[3])) { opl_size=d[3]; doom_opl_reset(); }
        break;
    }
}
static int opl_chip_sample(int loop)
{
    while(!opl_delay) {
        if(opl_pos==opl_size) {
            if(!loop || !opl_size) { opl_size=0; return 0; }
            opl_pos=0;
            doom_opl_reset();
        }
        unsigned reg=opl_score[opl_pos++];
        if(reg) {
            if(opl_pos>=opl_size) { opl_size=0; return 0; }
            doom_opl_write(reg,opl_score[opl_pos++]);
        } else {
            for(unsigned shift=0;shift<=28u && opl_pos<opl_size;shift+=7u) {
                unsigned byte=opl_score[opl_pos++];
                opl_delay|=(byte&127u)<<shift;
                if(!(byte&128u)) break;
            }
            if(!opl_delay) { opl_size=0; return 0; }
        }
    }
    --opl_delay;
    return doom_opl_step();
}
static int opl_sample(int loop)
{
    if(!opl_size) return 0;
    int sum=0;
    opl_phase+=CHIP_CLOCK;
    while(opl_phase>=CHIP_DIV) {
        opl_phase-=CHIP_DIV;
        sum+=opl_chip_sample(loop);
        if(!opl_size) return 0;
    }
    /* Box filter four or five chip frames. A fixed ~2x gain follows. */
    return (sum*7)>>4;
}
#endif
