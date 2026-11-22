#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Convert the verified shareware WAD's scores to vanilla OPL2 register streams."""
import ctypes
from ctypes.util import find_library
import gzip
from pathlib import Path
import struct
import subprocess
import sys


def read_wad(path):
    data = path.read_bytes()
    if data[:2] == b'\x1f\x8b':
        data = gzip.decompress(data)
    magic, count, directory = struct.unpack_from('<4sII', data)
    assert magic == b'IWAD' and directory + 16 * count <= len(data)
    lumps = {}
    for i in range(count):
        start, size, name = struct.unpack_from('<II8s', data, directory + i*16)
        assert start + size <= len(data)
        lumps[name.rstrip(b'\0').decode('ascii')] = data[start:start+size]
    return lumps


def leb(n):
    assert n >= 0
    out = bytearray()
    while n >= 128:
        out.append((n & 127) | 128)
        n >>= 7
    return out + bytes([n])


def tag(score):
    length, index = struct.unpack_from('<HH', score, 4)
    assert score[:4] == b'MUS\x1a' and index + length <= len(score)
    h = 2166136261
    for c in score[:index+length]:
        h = ((h ^ c) * 16777619) & 0xffffffff
    return h


def build(wad, capture, out):
    lumps = read_wad(wad)
    names = [f'D_E1M{i}' for i in range(1,10)] + ['D_INTER','D_INTRO','D_VICTOR','D_INTROA']
    bank, score_path, midi = [out / f'opl-{ext}.tmp' for ext in ['bank','score','mid']]
    bank.write_bytes(lumps['GENMIDI'])
    result = bytearray()
    index = []
    lib = ctypes.CDLL(find_library('lz4'))
    compress = lib.LZ4_compress_HC
    compress.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    compress.restype = ctypes.c_int
    tags = set()
    for name in names:
        score = lumps[name]
        h = tag(score)
        assert h not in tags
        tags.add(h)
        score_path.write_bytes(score)
        writes = subprocess.check_output([capture, bank, score_path, midi], text=True, timeout=30)
        stream = bytearray()
        last = 0
        # Identical register latch writes have no side effects for this range.
        # Keep control registers and repeated key writes, which can. All
        # voice programming uses these pairs, with register zero as a delay tag.
        values = {}
        for line in writes.splitlines():
            us, reg, val = map(int, line.split())
            step = (us*3579545 + 36000000)//72000000
            assert step >= last
            if reg < 0:
                if step == last: step += 1
                stream.append(0)
                stream.extend(leb(step-last))
                break
            if 0x20 <= reg <= 0xf5 and not 0xb0 <= reg <= 0xbd and values.get(reg) == val:
                continue
            values[reg] = val
            if step != last:
                stream.append(0)
                stream.extend(leb(step-last))
                last = step
            stream.extend([reg,val])
        else:
            raise ValueError('no end marker')
        assert 0 < len(stream) <= 160 * 1024
        buf = ctypes.create_string_buffer(len(stream)*2)
        size = compress(bytes(stream),buf,len(stream),len(buf),12)
        assert 0 < size < len(stream)
        index.append((h, len(result), size, len(stream)))
        result.extend(buf.raw[:size])
        print(f'{name}: {size:6} bytes, {step * 72 / 3579545:6.1f} s')
    for p in (bank,score_path,midi):
        p.unlink()
    header = struct.pack('<I',len(index)) + b''.join(struct.pack('<IIII',*t) for t in index)
    (out / 'music.opl').write_bytes(header + result)
    print(f'OPL2 register streams: {len(header)+len(result)} bytes for {len(index)} tracks')


if __name__ == '__main__':
    build(*(Path(x).resolve() for x in sys.argv[1:]))
