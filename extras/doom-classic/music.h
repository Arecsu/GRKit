/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GRKIT_DOOM_MUSIC_H
#define GRKIT_DOOM_MUSIC_H

/* Bounded MUS sequencer and integer synth. The notes and arrangement are from
 * the WAD; these compact voices are not a General MIDI sound bank. */
#define MUSIC_HZ 140u
#define MUSIC_RATE 11025u
#define MUSIC_VOICES 24u

struct mus_voice {
    unsigned phase, step, age;
    int level;
    unsigned char active, channel, note, program, release;
};
struct mus_mix {
    const unsigned char *begin, *end, *at;
    unsigned delay, time, noise;
    unsigned char program[16], velocity[16], volume[16], pan[16], expression[16];
    signed char pitch[16];
    struct mus_voice voices[MUSIC_VOICES];
};

static void mus_controls(struct mus_mix *m, unsigned ch)
{
    m->program[ch] = 0; m->velocity[ch] = 127; m->volume[ch] = 100;
    m->pan[ch] = 64; m->expression[ch] = 127; m->pitch[ch] = 0;
}

static void mus_reset_voices(struct mus_mix *m)
{
    for (unsigned i = 0; i < MUSIC_VOICES; ++i) m->voices[i].active = 0;
    for (unsigned ch = 0; ch < 16; ++ch) mus_controls(m, ch);
}

static void mus_restart(struct mus_mix *m, const unsigned char *score, unsigned length)
{
    m->at = m->begin = score;
    m->end = score ? score + length : 0;
    m->delay = m->time = 0;
    m->noise = 1;
    mus_reset_voices(m);
}

static unsigned mus_step(unsigned note, int pitch)
{
    /* C4 through B4, as phase steps at MUSIC_RATE, rounded to nearest. */
    static const unsigned steps[] = {101920476, 107980983, 114401866, 121204555,
        128411753, 136047513, 144137319, 152708170, 161788671, 171409126,
        181601643, 192400238};
    unsigned step = steps[note % 12u], octave = note / 12u;
    if (octave < 5) step >>= 5u - octave;
    else {
        if (step > (0x70000000u >> (octave-5u))) return 0;
        step <<= octave - 5u;
    }
    /* Approximate the standard ±2-semitone channel bend. */
    return (unsigned)((int)step + (int)(step >> 10) * pitch);
}

static void mus_note(struct mus_mix *m, unsigned ch, unsigned note, unsigned velocity)
{
    unsigned slot = MUSIC_VOICES;
    unsigned quietest = 0;
    for (unsigned i = 0; i < MUSIC_VOICES; ++i) {
        struct mus_voice *v = &m->voices[i];
        if (v->active && v->channel == ch && v->note == note) {
            if (!velocity) { v->release = 1; continue; }
            slot = i;
            break;
        }
        if (!v->active && slot == MUSIC_VOICES) slot = i;
        if (v->level < m->voices[quietest].level) quietest = i;
    }
    if (!velocity) return;
    if (slot == MUSIC_VOICES) slot = quietest;
    struct mus_voice *v = &m->voices[slot];
    v->phase = v->age = 0;
    v->channel = (unsigned char)ch;
    v->program = m->program[ch];
    v->note = (unsigned char)note;
    v->step = mus_step(note, m->pitch[ch]);
    v->level = (int)velocity * 8;
    v->release = 0;
    v->active = 1;
}

static void mus_events(struct mus_mix *m, int loop)
{
    if (m->delay && --m->delay) return;
    /* A malformed score or a loop with no delay cannot stall audio. */
    for (unsigned budget = 0; m->at && m->at < m->end && budget < 256; ++budget) {
        unsigned desc = *m->at++, type = (desc >> 4) & 7u, ch = desc & 15u;
        if (type == 6) {
            if (!loop) break;
            mus_reset_voices(m);
            m->at = m->begin;
            continue;
        }
        if (m->at == m->end) break;
        unsigned a = *m->at++;
        switch (type) {
        case 0: mus_note(m, ch, a & 127u, 0); break;
        case 1:
            if (a & 128u) {
                if (m->at == m->end) goto bad;
                m->velocity[ch] = *m->at++ & 127u;
            }
            mus_note(m, ch, a & 127u, m->velocity[ch]);
            break;
        case 2:
            m->pitch[ch] = (signed char)((int)a - 128);
            for (unsigned i = 0; i < MUSIC_VOICES; ++i)
                if (m->voices[i].active && m->voices[i].channel == ch)
                    m->voices[i].step = mus_step(m->voices[i].note, m->pitch[ch]);
            break;
        case 3:
            if (a == 14) mus_controls(m, ch);
            if (a == 10 || a == 11)
                for (unsigned i = 0; i < MUSIC_VOICES; ++i)
                    if (m->voices[i].channel == ch) m->voices[i].active = 0;
            break;
        case 4: {
            if (m->at == m->end) goto bad;
            unsigned value = *m->at++ & 127u;
            if (a == 0) m->program[ch] = (unsigned char)value;
            if (a == 3) m->volume[ch] = (unsigned char)value;
            if (a == 4) m->pan[ch] = (unsigned char)value;
            if (a == 5) m->expression[ch] = (unsigned char)value;
            break;
        }
        default: goto bad;
        }
        if (!(desc & 128u)) continue;
        unsigned delay = 0, complete = 0;
        for (unsigned i = 0; i < 4 && m->at < m->end; ++i) {
            unsigned byte = *m->at++;
            delay = (delay << 7) | (byte & 127);
            if (!(byte & 128)) { complete = 1; break; }
        }
        if (!complete) break;
        if (delay) { m->delay = delay; return; }
    }
bad:
    m->at = 0;
    for (unsigned i = 0; i < MUSIC_VOICES; ++i) m->voices[i].active = 0;
}

static int mus_triangle(unsigned phase)
{
    unsigned p = phase >> 23;
    return p < 256 ? (int)p - 128 : 383 - (int)p;
}

static void mus_sample(struct mus_mix *m, int loop, int *left, int *right)
{
    if (m->time >= MUSIC_RATE) { m->time -= MUSIC_RATE; mus_events(m, loop); }
    m->time += MUSIC_HZ;
    if (!m->at) return;
    m->noise = (m->noise >> 1) ^ (0x80200003u & (0u - (m->noise & 1u)));
    for (unsigned i = 0; i < MUSIC_VOICES; ++i) {
        struct mus_voice *v = &m->voices[i];
        if (!v->active) continue;
        unsigned ch = v->channel;
        if (ch == 15 && v->age > 900) v->release = 1;
        if (v->release && (v->level -= ch == 15 ? 4 : 2) <= 0) { v->active = 0; continue; }
        int wave;
        if (ch == 15) {
            wave = (int)(m->noise & 255u) - 128;
            if (v->note <= 36) wave = (wave + 3*mus_triangle(v->phase)) / 4;
        } else {
            wave = mus_triangle(v->phase);
            unsigned family = v->program >> 3;
            if (family == 3 || family == 4 || family == 10) wave = (3*wave + mus_triangle(v->phase*3u)) / 4;
            else if (family == 2 || family == 7 || family == 8) wave = (wave + (v->phase >> 31 ? 100 : -100)) / 2;
        }
        v->phase += v->step;
        if (v->age < 10000) ++v->age;
        int attack = v->age < 24u ? (int)v->age : 24;
        int s = (wave * v->level * attack) >> 12;
        s = (s * m->volume[ch] * m->expression[ch]) >> 14;
        *left += s * (127 - m->pan[ch]) >> 7;
        *right += s * m->pan[ch] >> 7;
    }
}
#endif
