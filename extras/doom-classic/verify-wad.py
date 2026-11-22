#!/usr/bin/env python3
"""Accept only the tested DOOM shareware IWAD, raw or gzip-compressed."""
import gzip
import hashlib
from pathlib import Path
import sys

SIZE = 4196020
SHA256 = '1d7d43be501e67d927e415e0b8f3e29c3bf33075e859721816f652a526cac771'

if len(sys.argv) != 3:
    sys.exit(f'Usage: {sys.argv[0]} doom1.wad[.gz] verified-output.wad')
with open(sys.argv[1], 'rb') as file:
    compressed = file.read(2) == b'\x1f\x8b'
    file.seek(0)
    if compressed:
        with gzip.GzipFile(fileobj=file) as stream:
            wad = stream.read(SIZE + 1)
    else:
        wad = file.read(SIZE + 1)
if len(wad) != SIZE or hashlib.sha256(wad).hexdigest() != SHA256:
    sys.exit('Input does not match the tested DOOM shareware IWAD')
Path(sys.argv[2]).write_bytes(wad)
