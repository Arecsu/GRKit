/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host-only: use Chocolate Doom's vanilla DMX sequencer and capture the
 * YM3812 register writes instead of opening an audio device. GPL-2.0+. */
#include <inttypes.h>
#include "i_oplmusic.c"

static uint64_t play_time;
static struct { uint64_t when; opl_callback_t cb; void *data; } queue[64];
static unsigned queued;

void OPL_SetPaused(int paused) { (void)paused; }
void OPL_Lock(void) {}
void OPL_Unlock(void) {}
void OPL_ClearCallbacks(void) { queued=0; }
void OPL_SetCallback(uint64_t delay,opl_callback_t cb,void *data) {
    if(queued==sizeof(queue)/sizeof(*queue)) exit(5);
    queue[queued].when=play_time+delay;
    queue[queued].cb=cb;
    queue[queued++].data=data;
}
void OPL_WriteRegister(int reg,int value) {
    if(reg<=0 || reg>255 || (unsigned)value>255 ||
       (reg==4 && (value&3)) || (reg==0xbd && (value&0x20))) exit(6);
    printf("%" PRIu64 " %d %d\n",play_time,reg,value);
}
void OPL_AdjustCallbacks(float factor) {
    for(unsigned i=0;i<queued;++i) queue[i].when=play_time+(uint64_t)((queue[i].when-play_time)/factor);
}
void I_Error(const char *format,...) { fprintf(stderr,"MIDI parser: %s\n",format); exit(7); }
FILE *M_fopen(const char *name,const char *mode) { return fopen(name,mode); }
void *I_Realloc(void *p,size_t size) {
    void *r=realloc(p,size);
    if(!r && size) exit(8);
    return r;
}
void *Z_Malloc(int size,int tag,void *user) {
    (void)tag;
    void *p=I_Realloc(NULL,size);
    if(user) *(void **)user=p;
    return p;
}
void Z_Free(void *p) { free(p); }

int main(int argc,char **argv) {
    if(argc!=4) return 2;
    unsigned char bank[11908];
    FILE *fp=fopen(argv[1],"rb");
    if(!fp || fread(bank,1,sizeof bank,fp)!=sizeof bank || memcmp(bank,"#OPL_II#",8)) return 3;
    fclose(fp);
    main_instrs=(genmidi_instr_t *)(bank+8);
    percussion_instrs=main_instrs+GENMIDI_NUM_INSTRS;
    unsigned char score[65536];
    fp=fopen(argv[2],"rb");
    if(!fp) return 3;
    size_t size=fread(score,1,sizeof score,fp);
    if(ferror(fp) || !feof(fp)) return 3;
    fclose(fp);
    MEMFILE *in=mem_fopen_read(score,size), *out=mem_fopen_write();
    if(mus2mid(in,out)) return 4;
    void *data;
    size_t length;
    mem_get_buf(out,&data,&length);
    fp=fopen(argv[3],"wb");
    if(!fp || fwrite(data,1,length,fp)!=length || fclose(fp)) return 3;
    mem_fclose(in);
    mem_fclose(out);
    midi_file_t *track=MIDI_LoadFile(argv[3]);
    if(!track) return 4;
    num_opl_voices=OPL_NUM_VOICES;
    InitVoices();
    music_initialized=true;
    I_OPL_SetMusicVolume(110);
    OPL_WriteRegister(1,0x20); /* enable YM3812 wave select */
    OPL_WriteRegister(8,0x40); /* same keyboard split as DMX */
    I_OPL_PlaySong(track,false);
    for(unsigned count=0;queued;++count) {
        if(count>1000000u) return 5;
        unsigned next=0;
        for(unsigned i=1;i<queued;++i) if(queue[i].when<queue[next].when) next=i;
        play_time=queue[next].when;
        opl_callback_t cb=queue[next].cb;
        void *arg=queue[next].data;
        memmove(queue+next,queue+next+1,(--queued-next)*sizeof(*queue));
        cb(arg);
    }
    I_OPL_StopSong();
    MIDI_FreeFile(track);
    printf("%" PRIu64 " -1 0\n",play_time+5000); /* DMX loop turnaround */
    return 0;
}
