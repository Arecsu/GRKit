#!/usr/bin/env python3
"""Generate bounded immutable WAV clips from the user's verified shareware IWAD."""
from pathlib import Path
import struct
import sys
import wave

wad = Path(sys.argv[1]).read_bytes()
out = Path(sys.argv[2]).resolve()
count, directory = struct.unpack_from('<II', wad, 4)
clips = {}
for i in range(count):
    off, length, name = struct.unpack_from('<II8s', wad, directory + 16*i)
    clips[name.rstrip(b'\0')] = wad[off:off + length]

# Short effects, not a PCM streaming channel. Caps clip/volume storage and
# avoids leaving a long sound running after the game closes.
# Engine cue IDs are the 1-based positions here (build-engine.sh).
clips_by_cue = ((b'DSPISTOL', 200), (b'DSSHOTGN', 200), (b'DSDOROPN', 200),
                (b'DSITEMUP', 200), (b'DSPOSIT1', 150), (b'DSPLPAIN', 150),
                (b'DSPODTH1', 150))
# Peak targets in signed 16-bit PCM. Keep headroom at the highest setting.
levels = (4096, 14336, 30720)
asm = ['.section .rodata', '.balign 4', '.global doom_sfx_clips', 'doom_sfx_clips:']
assets = []
for cue, (name, ms) in enumerate(clips_by_cue):
    lump = clips[name]
    version, source_hz, size = struct.unpack_from('<HHI', lump)
    if version != 3 or not 8000 <= source_hz <= 44100 or not 0 < size <= len(lump)-8:
        sys.exit(f'Unsupported sound lump: {name!r}')
    samples = lump[8:8 + size]
    frames = min(48 * ms, len(samples)*48000//source_hz)
    shaped = [(samples[i*source_hz//48000] - 128) * min(480, frames-1-i, i)
              for i in range(frames)]
    peak = max(abs(sample) for sample in shaped)
    if not peak:
        sys.exit(f'Unexpected silent sound lump: {name!r}')
    for j, gain in enumerate(levels):
        label = f'doom_cue_{cue}_{j}'
        path = out / f'{label}.wav'
        # Match the camera's built-in WAVs: 48 kHz, signed 16-bit stereo.
        pcm = bytearray(frames * 4)
        for i, shaped_sample in enumerate(shaped):
            sample = shaped_sample * gain // peak
            struct.pack_into('<hh', pcm, i*4, sample, sample)
        with wave.open(str(path), 'wb') as f:
            f.setparams((2, 2, 48000, 0, 'NONE', 'not compressed'))
            f.writeframes(pcm)
        asm += [f'.word {label}', f'.word {path.stat().st_size}']
        assets += ['.balign 4', f'{label}:', f'.incbin "{path}"']
(out / 'sfx.S').write_text('\n'.join(asm + assets) + '\n', encoding='ascii')
