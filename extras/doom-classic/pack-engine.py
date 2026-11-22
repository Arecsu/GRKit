#!/usr/bin/env python3
"""Pack an ARM ROPI/RWPI engine with a relocatable writable-state template."""
from pathlib import Path
import struct
import sys

DATA_LINK = 0x10000000
EXPORTS = ('game_dispatch', 'game_call')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def word(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def pack(elf_path, out):
    elf = elf_path.read_bytes()
    require(elf[:7] == b'\x7fELF\x01\x01\x01' and struct.unpack_from('<HH', elf, 16) == (2, 40),
            'expected a little-endian ARM32 executable')
    shoff = word(elf, 32)
    stride, count, strings = struct.unpack_from('<HHH', elf, 46)
    require(stride == 40 and 0 < strings < count, 'invalid section table')
    sections = [struct.unpack_from('<10I', elf, shoff + i * stride) for i in range(count)]

    def contents(section):
        return elf[section[4]:section[4] + section[5]]

    def name(table, offset):
        return table[offset:table.index(0, offset)].decode('ascii')

    section_names = contents(sections[strings])
    ids = {name(section_names, s[0]): i for i, s in enumerate(sections)}
    text_id, data_id, bss_id = (ids[x] for x in ('.text', '.data', '.bss'))
    text, data, bss = [sections[i] for i in (text_id, data_id, bss_id)]
    require(text[3] == 0 and data[3] == DATA_LINK and bss[3] == DATA_LINK + data[5],
            'unexpected engine link layout')
    require(all(not (s[2] & 2) or i in (text_id, data_id, bss_id) for i, s in enumerate(sections)),
            'unexpected mapped section')
    require(bss[1] == 8 and max(data[8], bss[8]) <= 16 and max(text[8], 4) <= 16,
            'bad section type or alignment')
    readonly, initial = contents(text), contents(data)
    state_bytes = data[5] + bss[5]
    require(len(readonly) < 512 * 1024 and state_bytes < 1024 * 1024, 'engine exceeds its budget')
    table = sections[ids['.symtab']]
    symbols = list(struct.iter_unpack('<IIIBBH', contents(table)))
    symbol_names = contents(sections[table[6]])
    exports = {name(symbol_names, sym[0]): sym[1] for sym in symbols if sym[0] and sym[5] == text_id}
    require(all(entry in exports and 0 <= exports[entry] < len(readonly) for entry in EXPORTS),
            'missing engine export')
    require(not any(sym[0] and not sym[5] for sym in symbols), 'unresolved symbol')

    ro_fixes, rw_fixes = {}, {}
    for section in sections:
        if not section[5] or section[1] not in (4, 9):
            continue
        dst = section[7]
        require(section[1] == 9 and section[6] == ids['.symtab'] and dst in (text_id, data_id),
                'unexpected relocation section')
        for address, info in struct.iter_unpack('<II', contents(section)):
            kind, target = info & 255, symbols[info >> 8][5]
            offset = address - sections[dst][3]
            if kind == 2:  # R_ARM_ABS32: linked word includes both symbol and addend.
                stream = readonly if dst == text_id else initial
                require(offset % 4 == 0 and 0 <= offset <= len(stream) - 4, 'bad fixup offset')
                value = word(stream, offset)
                if target == text_id:
                    require(value < len(readonly), 'bad engine code pointer')
                else:
                    require(dst == data_id and target in (data_id, bss_id) and
                            DATA_LINK <= value <= DATA_LINK + state_bytes, 'bad engine state pointer')
                bucket = ro_fixes if dst == text_id else rw_fixes
                require(offset not in bucket, 'duplicate pointer fixup')
                bucket[offset] = value
            else:
                # PC-relative references stay within RO. The linker resolved
                # SBREL32 and Thumb MOVW/MOVT_BREL against the private state
                # offset; r9 supplies the state base at both load addresses.
                require(dst == text_id and ((kind in (3, 10, 28, 29, 30, 49, 50) and target == text_id) or
                        (kind in (9, 87, 88) and target in (data_id, bss_id))),
                        f'unsupported relocation {kind}, section {dst} -> {target}')

    (out / 'engine.text').write_bytes(readonly)
    (out / 'engine.data').write_bytes(initial)
    lines = ['.syntax unified', '.section .rodata.doom_engine,"a",%progbits', '.balign 16',
             '.global doom_engine_code', 'doom_engine_code:']
    cursor = 0
    for offset, value in sorted(ro_fixes.items()):
        if offset != cursor:
            lines.append(f'.incbin "{out}/engine.text", {cursor}, {offset - cursor}')
        lines.append(f'.word doom_engine_code + {value}')
        cursor = offset + 4
    if cursor < len(readonly):
        lines.append(f'.incbin "{out}/engine.text", {cursor}, {len(readonly) - cursor}')
    lines += ['.balign 16', '.global doom_engine_template', 'doom_engine_template:',
              f'.incbin "{out}/engine.data"', '.balign 4', '.global doom_engine_fixups', 'doom_engine_fixups:']
    lines.extend(f'.word {offset}' for offset in sorted(rw_fixes))
    lines += ['.section .note.GNU-stack,"",%progbits']
    (out / 'engine-image.S').write_text('\n'.join(lines) + '\n', encoding='ascii')
    defines = {'DATA_BYTES': data[5], 'STATE_BYTES': state_bytes, 'FIXUPS': len(rw_fixes),
               **{entry.upper(): exports[entry] for entry in EXPORTS}}
    (out / 'engine-layout.h').write_text(''.join(f'#define DOOM_ENGINE_{k} {v}u\n' for k, v in defines.items()),
                                         encoding='ascii')
    print(f'Packed engine: {len(readonly)} RO bytes, {state_bytes} state bytes, {len(rw_fixes)} state fixups')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(f'Usage: {sys.argv[0]} input.elf output-directory')
    pack(Path(sys.argv[1]), Path(sys.argv[2]).resolve())
