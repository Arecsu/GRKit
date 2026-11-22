#ifndef GRKIT_DOOM_STREAM_H
#define GRKIT_DOOM_STREAM_H
/* One bounded block of the engine's signed stereo PCM, translated to the
   GR IV's native WAV format. The caller owns storage and playback lifetime. */
#define DOOM_STREAM_INPUT_FRAMES 512U
#define DOOM_STREAM_OUTPUT_FRAMES ((DOOM_STREAM_INPUT_FRAMES * 640U + 146U) / 147U)
#define DOOM_STREAM_BYTES (44U + DOOM_STREAM_OUTPUT_FRAMES * 4U)

#if defined(GRKIT_GRMOD_PROBE) || defined(GRKIT_DOOM_STREAM_TEST)
static void doom_stream_wav(volatile u32 *wav, const short *pcm, u32 level)
{
    wav[0]=0x46464952U; wav[1]=DOOM_STREAM_BYTES-8U; wav[2]=0x45564157U;
    wav[3]=0x20746d66U; wav[4]=16U; wav[5]=0x00020001U;
    wav[6]=48000U; wav[7]=192000U; wav[8]=0x00100004U;
    wav[9]=0x61746164U; wav[10]=DOOM_STREAM_BYTES-44U;
    u32 index=0, fraction=0, scale=level==3U ? 4U : level;
    /* Nominal full-volume signal is 2x the engine mix. The soft knee adds
       headroom for overlapping shots and music without hard clipping. */
    volatile short *dest=(volatile short *)(wav+11);
    for(u32 i=0;i<DOOM_STREAM_OUTPUT_FRAMES;++i) {
        u32 next=index+1U<DOOM_STREAM_INPUT_FRAMES ? index+1U : index;
        /* Convert the fractional position to Q7 without a runtime divide. */
        int weight=(int)((fraction*205U)>>10);
        for(u32 ch=0;ch<2U;++ch) {
            int a=pcm[2U*index+ch], b=pcm[2U*next+ch];
            int sample=a+(((b-a)*weight)>>7);
            sample=sample*(int)scale/2;
            int magnitude=sample<0 ? -sample : sample;
            if(magnitude>24576) magnitude=24576+((magnitude-24576)>>3);
            *dest++=(short)(sample<0 ? -magnitude : magnitude);
        }
        fraction+=147U;
        if(fraction>=640U) { fraction-=640U; ++index; }
    }
}
#endif
#endif
