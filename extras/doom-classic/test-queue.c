/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include "doom_queue.h"
typedef uint32_t u32;
#define GRKIT_DOOM_STREAM_TEST 1
#include "doom_stream.h"

static void put(struct DoomQueue *q,unsigned index,unsigned starts)
{
    assert(index==doom_queue_free(q));
    assert(doom_queue_prime(q,index)==starts);
}

int main(void)
{
    struct DoomQueue q={0};
    put(&q,1,0);
    put(&q,2,1);
    put(&q,3,0);
    assert(!doom_queue_free(&q));
    for(unsigned i=0;i<3000U;++i) {
        unsigned old=q.active, next=q.next, staged=q.staged;
        doom_queue_complete(&q);
        assert(q.active==next && q.next==staged && q.staged==0);
        put(&q,old,0);
        assert(q.active!=q.next && q.next!=q.staged && q.active!=q.staged);
    }
    doom_queue_complete(&q);
    doom_queue_complete(&q); /* no staged block */
    assert(q.active && !q.next && !doom_queue_free(&q));
    doom_queue_complete(&q); /* drain */
    assert(!q.active && !q.next && !q.staged);
    put(&q,1,0);
    put(&q,2,1);
    doom_queue_clear(&q); /* explicit stop */
    assert(doom_queue_free(&q)==1);

    short input[DOOM_STREAM_INPUT_FRAMES*2];
    for(unsigned i=0;i<DOOM_STREAM_INPUT_FRAMES;i++) {
        input[i*2]=12000;
        input[i*2+1]=-32768;
    }
    u32 wav[DOOM_STREAM_BYTES/4+1];
    wav[DOOM_STREAM_BYTES/4]=0xfeedfaceU;
    doom_stream_wav(wav,input,3);
    assert(wav[0]==0x46464952U && wav[6]==48000U && wav[10]==DOOM_STREAM_BYTES-44U);
    assert(wav[DOOM_STREAM_BYTES/4]==0xfeedfaceU);
    for(unsigned i=11;i<DOOM_STREAM_BYTES/4;++i) {
        assert((short)wav[i]==24000);
        assert((short)(wav[i]>>16)==-29696);
    }
    return 0;
}
