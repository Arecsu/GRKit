/* SPDX-License-Identifier: MIT */
#ifndef GRKIT_DMG_AUDIO_H
#define GRKIT_DMG_AUDIO_H

/* DMG register semantics and divider clocks: https://gbdev.io/pandocs/Audio_details.html
 * The host CPU supplies elapsed T-cycles, not bus-cycle timestamps. */
#define GB_AUDIO_FRAMES 512u
#define GB_AUDIO_BLOCKS 4u
#define GB_AUDIO_RATE 11025u
#define GB_CPU_RATE 4194304u

struct DmgVoice {
    u32 timer, length, period, phase, volume, env_clock, env_running, enabled, started;
};
struct DmgAudio {
    struct DmgVoice voice[4];
    u8 reg[0x30];
    u32 div, step, noise, wave, sweep, sweep_clock, sweep_live, sweep_neg;
    u32 sample_left, sample_fraction;
    int area[2], dc[2];
    u32 rd, count, frames, level, primed;
    short pcm[GB_AUDIO_BLOCKS][2u * GB_AUDIO_FRAMES];
};

static const u8 dmg_env_reg[4]={2,7,10,17};
static const u8 dmg_len_reg[4]={4,9,14,19};

static u32 dmg_dac(const struct DmgAudio *a,u32 ch)
{
    return a->reg[dmg_env_reg[ch]] & (ch==2 ? 0x80u : 0xf8u);
}

static u32 dmg_interval(const struct DmgAudio *a,u32 ch)
{
    if (ch<3) return (2048u-a->voice[ch].period) << (ch==2 ? 1 : 2);
    u32 nr=a->reg[18], divisor=nr&7u;
    return (nr>>4)>=14u ? 0x100000u : (divisor ? divisor*16u : 8u) << (nr>>4);
}

static int dmg_sweep(struct DmgAudio *a)
{
    u32 nr=a->reg[0];
    int delta=a->sweep>>(nr&7u);
    if (nr&8u) { delta=-delta; a->sweep_neg=1; }
    int result=(int)a->sweep+delta;
    if (result>2047) a->voice[0].enabled=0;
    return result;
}

static void dmg_frame_clock(struct DmgAudio *a)
{
    if (!(a->reg[0x16]&0x80)) return;
    if (!(a->step&1u)) {
        for (u32 ch=0;ch<4;++ch) {
            struct DmgVoice *v=&a->voice[ch];
            if ((a->reg[dmg_len_reg[ch]]&0x40u) && v->length && !--v->length) v->enabled=0;
        }
    }
    if (a->step==2u || a->step==6u) {
        if (a->sweep_clock && !--a->sweep_clock) {
            u32 nr=a->reg[0], pace=(nr>>4)&7u;
            a->sweep_clock=pace ? pace : 8u;
            if (a->sweep_live && pace) {
                int result=dmg_sweep(a);
                if (result<=2047 && (nr&7u)) {
                    a->sweep=a->voice[0].period=(u32)result;
                    (void)dmg_sweep(a);
                }
            }
        }
    }
    if (a->step==7u) {
        for (u32 ch=0;ch<4;++ch) if (ch!=2) {
            struct DmgVoice *v=&a->voice[ch];
            u32 nr=a->reg[dmg_env_reg[ch]], pace=nr&7u;
            if (v->env_running && !--v->env_clock) {
                v->env_clock=pace ? pace : 8u;
                if (pace) {
                    int next=(int)v->volume+((nr&8u) ? 1 : -1);
                    if ((u32)next<=15u) v->volume=(u32)next;
                    else v->env_running=0;
                }
            }
        }
    }
    a->step=(a->step+1u)&7u;
}

static void dmg_div_reset(struct DmgAudio *a)
{
    if (a->div&4096u) dmg_frame_clock(a);
    a->div=0;
}

static void dmg_trigger(struct DmgAudio *a,u32 ch)
{
    struct DmgVoice *v=&a->voice[ch];
    v->enabled=dmg_dac(a,ch)!=0;
    v->timer=dmg_interval(a,ch);
    u32 env=a->reg[dmg_env_reg[ch]];
    if (ch==2) v->phase=0; /* Keep the last wave sample until the next fetch. */
    else {
        v->volume=env>>4;
        v->env_clock=env&7u;
        if (!v->env_clock) v->env_clock=8;
        if (a->step==7u) ++v->env_clock;
        v->env_running=1;
    }
    if (ch==3) a->noise=0x7fffu;
    if (ch==0) {
        u32 nr=a->reg[0];
        a->sweep=v->period;
        a->sweep_clock=(nr>>4)&7u;
        a->sweep_live=a->sweep_clock || (nr&7u);
        if (!a->sweep_clock) a->sweep_clock=8;
        a->sweep_neg=0;
        if (nr&7u) (void)dmg_sweep(a);
    }
}

static u8 dmg_read(const struct DmgAudio *a,u32 addr)
{
    static const u8 mask[0x17]={0x80,0x3f,0,0xff,0xbf,0xff,0x3f,0,0xff,0xbf,
                                0x7f,0xff,0x9f,0xff,0xbf,0xff,0xff,0,0,0xbf,0,0,0x70};
    u32 i=addr-0xff10u;
    if (i<0x16) return a->reg[i]|mask[i];
    if (i==0x16) {
        u32 value=a->reg[0x16]|mask[0x16];
        for (u32 ch=0;ch<4;++ch) value|=a->voice[ch].enabled<<ch;
        return value;
    }
    if (i>=0x20 && i<0x30) {
        const struct DmgVoice *wave=&a->voice[2];
        if (!wave->enabled) return a->reg[i];
        return wave->timer+2u>=dmg_interval(a,2) ? a->reg[0x20+(wave->phase>>1)] : 0xffu;
    }
    return 0xffu;
}

static void dmg_write(struct DmgAudio *a,u32 addr,u8 val)
{
    u32 i=addr-0xff10u;
    if (i>=0x20 && i<0x30) {
        struct DmgVoice *wave=&a->voice[2];
        if (!wave->enabled) a->reg[i]=val;
        else if (wave->timer+2u>=dmg_interval(a,2)) a->reg[0x20+(wave->phase>>1)]=val;
        return;
    }
    if (i==0x16) {
        u32 old=a->reg[i];
        a->reg[i]=val&0x80u;
        if (old && !a->reg[i]) {
            for (u32 j=0;j<0x16;++j) a->reg[j]=0;
            for (u32 ch=0;ch<4;++ch) {
                struct DmgVoice *v=&a->voice[ch];
                u32 length=v->length; /* DMG length registers survive power off. */
                *v=(struct DmgVoice){.length=length};
            }
        } else if (!old && a->reg[i]) {
            a->step=0; a->wave=0;
            a->sweep_live=a->sweep_clock=a->sweep_neg=0;
        }
        return;
    }
    if (i>=0x16 || i==5 || i==15) return;
    u32 ch=i<5 ? 0 : i<10 ? 1 : i<15 ? 2 : 3;
    struct DmgVoice *v=&a->voice[ch];
    u32 n=dmg_len_reg[ch];
    if (i==1 || i==6 || i==11 || i==16) v->length=ch==2 ? 256u-val : 64u-(val&63u);
    if (!a->reg[0x16]) return;
    u8 old=a->reg[i];
    a->reg[i]=val;
    if (i==0 && (old&8u) && !(val&8u) && a->sweep_neg) v->enabled=0;
    if (i==dmg_env_reg[ch] && !dmg_dac(a,ch)) v->enabled=0;
    if (ch<3 && i==n-1u) v->period=(v->period&0x700u)|val;
    if (i==n) {
        if (ch<3) v->period=(v->period&0xffu)|((val&7u)<<8);
        u32 extra=(val&0x40u) && (a->step&1u);
        if (extra && !(old&0x40u) && v->length && !--v->length) v->enabled=0;
        if (val&0x80u) {
            if (!v->length) v->length=(ch==2 ? 256u : 64u)-extra;
            dmg_trigger(a,ch);
        }
    }
}

/* Integrate a channel over a segment. This box filter avoids point-sampling
 * fast wave/noise transitions at the camera host's relatively low rate. */
static int dmg_area(struct DmgAudio *a,u32 ch,u32 cycles)
{
    if (!dmg_dac(a,ch)) return 0;
    struct DmgVoice *v=&a->voice[ch];
    if (!v->enabled) return 15*(int)cycles;
    static const u8 duty[4]={0x80,0x81,0xe1,0x7e};
    u32 interval=dmg_interval(a,ch);
    if (!v->timer) v->timer=interval;
    int area=0;
    while (cycles) {
        u32 part=cycles<v->timer ? cycles : v->timer;
        u32 sample=0;
        if (ch<2) {
            if (v->started && ((duty[a->reg[ch ? 6 : 1]>>6]>>v->phase)&1u)) sample=v->volume;
        } else if (ch==2) {
            u32 level=(a->reg[12]>>5)&3u;
            if (level) sample=a->wave>>(level-1u);
        } else if (!(a->noise&1u)) sample=v->volume;
        area+=(15-2*(int)sample)*(int)part;
        cycles-=part;
        v->timer-=part;
        if (!v->timer) {
            v->timer=interval;
            if (ch<2) {
                v->phase=(v->phase+1u)&7u;
                v->started=1;
            } else if (ch==2) {
                v->phase=(v->phase+1u)&31u;
                u32 byte=a->reg[0x20+(v->phase>>1)];
                a->wave=(v->phase&1u) ? byte&15u : byte>>4;
            } else if ((a->reg[18]>>4)<14u) {
                u32 bit=(a->noise^(a->noise>>1))&1u;
                a->noise=(a->noise>>1)|(bit<<14);
                if (a->reg[18]&8u) a->noise=(a->noise&~64u)|(bit<<6);
            }
        }
    }
    return area;
}

static void dmg_emit(struct DmgAudio *a)
{
    int out[2];
    for (u32 side=0;side<2;++side) {
        int input=a->area[side]>>4;
        out[side]=input-(a->dc[side]>>8);
        a->dc[side]+=((input*256)-a->dc[side])>>6;
        a->area[side]=0;
    }
    if (!a->level) return;
    if (a->count==GB_AUDIO_BLOCKS) {
        a->rd=(a->rd+1u)&(GB_AUDIO_BLOCKS-1u);
        --a->count;
    }
    short *p=a->pcm[(a->rd+a->count)&(GB_AUDIO_BLOCKS-1u)]+2u*a->frames;
    p[0]=(short)out[0]; p[1]=(short)out[1];
    if (++a->frames==GB_AUDIO_FRAMES) { a->frames=0; ++a->count; }
}

static void dmg_render(struct DmgAudio *a,u32 cycles)
{
    while (cycles) {
        u32 slice=a->sample_left, until_div=8192u-a->div;
        if (slice>until_div) slice=until_div;
        if (slice>cycles) slice=cycles;
        int left=0,right=0;
        for (u32 ch=0;ch<4;++ch) {
            int part=dmg_area(a,ch,slice);
            if (a->reg[0x15]&(0x10u<<ch)) left+=part;
            if (a->reg[0x15]&(1u<<ch)) right+=part;
        }
        a->area[0]+=left*(int)(((a->reg[0x14]>>4)&7u)+1u);
        a->area[1]+=right*(int)((a->reg[0x14]&7u)+1u);
        cycles-=slice;
        a->div+=slice;
        if (a->div==8192u) { a->div=0; dmg_frame_clock(a); }
        a->sample_left-=slice;
        if (!a->sample_left) {
            dmg_emit(a);
            a->sample_left=GB_CPU_RATE/GB_AUDIO_RATE;
            a->sample_fraction+=GB_CPU_RATE%GB_AUDIO_RATE;
            if (a->sample_fraction>=GB_AUDIO_RATE) { a->sample_fraction-=GB_AUDIO_RATE; ++a->sample_left; }
        }
    }
}
#endif
