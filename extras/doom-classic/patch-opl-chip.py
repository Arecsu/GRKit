#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a heap-free YM3812-only subset of the pinned MIT emu8950."""
from pathlib import Path
import sys

src, out = map(Path, sys.argv[1:])
s = (src / 'emu8950.c').read_text()


def cut(start, end):
    global s
    a = s.index(start)
    s = s[:a] + s[s.index(end, a):]


for name in ('math','stdio','stdlib','string'):
    s = s.replace(f'#include <{name}.h>\n', '')
s = s.replace('#include "emu8950.h"', '#include "emu8950.h"\n#include <stddef.h>\n'
              'void doom_memset(void *, int, int);\n#define memset doom_memset')
cut('#define dB2', 'static uint16_t tll_table')
s = s.replace('static uint16_t tll_table',
              'static const int kl_quarters[16]={0,72,96,111,120,129,135,141,144,150,153,156,159,162,165,168};\n'
              'static uint16_t tll_table')
s = s.replace('(int32_t)(kl_table[fnum] - dB2(3.000) * (7 - block))',
              '(kl_quarters[fnum] - 24 * (7 - block)) / 4')
s = s.replace('(uint16_t)((tmp >> (3 - kx)) / EG_STEP)', '(uint16_t)(((tmp >> (3 - kx)) * 16) / 3)')
cut('/* Note: to disable internal', 'static void makeSinTable')
cut('static void update_output(OPL *opl)', 'void OPL_reset(OPL *opl)')
s = s.replace('void OPL_reset(OPL *opl) {', '''/* GENMIDI percussion is played as melodic voices. The capture tool accepts
   neither rhythm mode nor timer starts, so no noise clocks are needed. */
static void update_output(OPL *opl) {
  update_ampm(opl);
  update_slots(opl);
  for (int i=0;i<9;++i) opl->ch_out[i]=_MO(calc_fm(opl,i));
}

void OPL_reset(OPL *opl) {''')
s = s.replace('  reset_rate_conversion_params(opl);\n','')
s = s.replace('  refresh_adpcm_object(opl);\n','')
cut('void OPL_setRate(', 'void OPL_writeReg(')
cut('    if (opl->adpcm) {\n      OPL_ADPCM_resetStatus', '    return;')
cut('    if (opl->adpcm != NULL && opl->chip_type', '  } else if (0x20')
s = s[:s.index('uint8_t OPL_readIO')]
s += '''
/* Local camera entry points. All data stays in the engine's private RW area. */
static OPL camera_opl;
void doom_opl_reset(void) {
    if (!table_initialized) initializeTables();
    memset(&camera_opl,0,sizeof camera_opl);
    camera_opl.chip_type=TYPE_YM3812;
    OPL_reset(&camera_opl);
}
void doom_opl_write(unsigned reg,unsigned val) { OPL_writeReg(&camera_opl,reg,val); }
int doom_opl_step(void) {
    update_output(&camera_opl);
    int sum=0;
    for (int i=0;i<9;++i) sum+=camera_opl.ch_out[i];
    return sum;
}
'''
(out / 'opl-chip.c').write_text(s)
for name in ('emu8950.h','emuadpcm.h','LICENSE'):
    (out / ('OPL-LICENSE' if name == 'LICENSE' else name)).write_bytes((src / name).read_bytes())
