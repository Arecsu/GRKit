/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compare the camera chip specialization with pristine emu8950 at its chip
 * clock, using the actual register data for all thirteen shareware tracks. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OPL_reset ref_opl_reset
#define OPL_writeReg ref_opl_write
#include "emu8950.h"
#undef OPL_reset
#undef OPL_writeReg
#include "music-opl.h"
void doom_memset(void *p,int c,int n) { memset(p,c,(size_t)n); }

int main(void) {
    unsigned count=doom_opl_tracks[0];
    assert(count==13);
    const unsigned *d=doom_opl_tracks+1;
    const unsigned char *blob=(const unsigned char *)(d+4*count);
    unsigned bytes=doom_opl_tracks_end-blob;
    for(unsigned track=0;track<count;++track,d+=4) {
        assert(d[3]<=sizeof opl_score && d[1]<=bytes && d[2]<=bytes-d[1]);
        assert(opl_decode(blob+d[1],d[2],d[3]));
        OPL *reference=OPL_new(49716*72,49716);
        assert(reference);
        OPL_setChipType(reference,2);
        doom_opl_reset();
        unsigned t=0, began=0;
        int min=0,max=0;
        for(unsigned pos=0;pos<d[3];) {
            unsigned r=opl_score[pos++];
            if(r) {
                assert(pos<d[3]);
                unsigned data=opl_score[pos++];
                if(t<49716*4u) { ref_opl_write(reference,r,data); doom_opl_write(r,data); }
            } else {
                unsigned len=0,shift=0,value;
                do {
                    assert(pos<d[3] && shift<28);
                    value=opl_score[pos++]; len|=(value&127u)<<shift; shift+=7;
                } while(value&128);
                assert(len && t+len>t);
                for(unsigned i=0;t+i<49716*4u && i<len;++i) {
                    int actual=doom_opl_step(), expected=OPL_calc(reference);
                    assert(actual==expected);
                    if(actual<min) min=actual;
                    if(actual>max) max=actual;
                    if(actual && !began) began=t+i+1;
                }
                t+=len;
            }
        }
        printf("track %2u: %u chip clocks, first notes %+d..%+d\n",track+1,t,min,max);
        fflush(stdout);
        /* Some songs intentionally start with a soft solo percussion hit. */
        assert(t>=49716*6u && t<49716*300u && max-min>(track ? 32 : 500) && began);
        OPL_delete(reference);
    }
    return 0;
}
