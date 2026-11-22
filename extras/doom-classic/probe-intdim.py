#!/usr/bin/env python3
"""Generate an allocation-only camera script; no native installer or game runs."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    sys.exit(f'Usage: {sys.argv[0]} output-LOADER.TTL')

# Start near the script sizes already known to work. Probe both sides of
# 65536 explicitly, then increase the size while keeping total use bounded.
sizes = (62239, 65535, 65536, 65537, 131072, 262144, 524288, 1048576)
path = r'C:\GRKIT\ALLOC.TXT'
lines = [
    f"filecreate logfh '{path}'",
    'if logfh < 0 end',
    "filewriteln logfh 'intdim probe: size in 32-bit words'",
    'fileclose logfh',
]
for i, size in enumerate(sizes):
    lines.extend([
        f"fileopen logfh '{path}' 1",
        'if logfh < 0 end',
        f"filewriteln logfh 'trying {size}'",
        'fileclose logfh',
        f'intdim probe{i} {size}',
        f"fileopen logfh '{path}' 1",
        'if logfh < 0 end',
        f"filewriteln logfh 'returned {size}'",
        'fileclose logfh',
    ])
lines.append('end')
Path(sys.argv[1]).write_bytes(('\r\n'.join(lines) + '\r\n').encode('ascii'))
