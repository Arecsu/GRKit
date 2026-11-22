#!/usr/bin/env python3
"""Add SD breadcrumbs to an exact local loader without changing its checks."""
from pathlib import Path
import sys

if len(sys.argv) != 3:
    sys.exit(f'Usage: {sys.argv[0]} original-LOADER.TTL output-LOADER.TTL')
source, output = map(Path, sys.argv[1:])
lines = source.read_text(encoding='ascii').splitlines()


def mark(anchor, message, *, after=False, counts=False):
    if lines.count(anchor) != 1:
        sys.exit(f'Expected exactly one loader line: {anchor}')
    offset = lines.index(anchor) + after
    lines[offset:offset] = [f"trace_line = '{message}'",
                            'call trace_plan' if counts else 'call trace_write']


mark(':plan_ready', 'scan plan found', after=True)
mark('if planmagic != 827150919 goto reject', 'plan decoded: module words', counts=True)
mark('intdim registry words', 'allocating registry')
mark(':icons_ready', 'icon allocation returned', after=True)
mark('intdim modulecode modulewords', 'allocating module words', counts=True)
mark('intdim modulecode modulewords', 'module allocation returned', after=True)
mark('intdim tailarea 62239', 'allocating tail')
mark('intdim tailarea 62239', 'tail allocation returned', after=True)
mark(':install', 'requesting installer', after=False)
mark(':reject', 'loader rejected', after=True)
lines.extend([
    ':trace_plan',
    'int2str trace_count modulewords',
    "strconcat trace_line ' '",
    'strconcat trace_line trace_count',
    'call trace_write',
    'return',
    ':trace_write',
    r"filesearch 'C:\GRKIT\TRACE.TXT'",
    'if result != 0 goto trace_append',
    r"filecreate tfh 'C:\GRKIT\TRACE.TXT'",
    'goto trace_opened',
    ':trace_append',
    r"fileopen tfh 'C:\GRKIT\TRACE.TXT' 1",
    ':trace_opened',
    'if tfh < 0 return',
    'filewriteln tfh trace_line',
    'fileclose tfh',
    'return',
])
output.write_bytes(('\r\n'.join(lines) + '\r\n').encode('ascii'))
