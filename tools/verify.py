#!/usr/bin/env python3
"""Validate the local zircon build, input manifest, and recorded QEMU results."""
import csv
import json
import runpy
import subprocess
import sys
from pathlib import Path

from board import require, sha, table

out = Path(sys.argv[1] if len(sys.argv) > 1 else 'out')
load = lambda file: json.loads((out/file).read_text())
board = load('target/board.json')
container = load('test/container.json')
require(board['merged_sha256'] == sha((out/'target/zircon.dtb').read_bytes()), 'merged DT')
for part in ('vendor_boot', 'dtbo'):
    key = 'vendor' if part == 'vendor_boot' else part
    require(board[key+'_sha256'] == container['template_sha256'][part], part)
require(board['ko_count'] == 206 and board['load_count'] == 181 and not board['missing_load'], 'ramdisk list')
image = (out/'Image').read_bytes()
require(sha(image) == container['image_sha256'] and image[56:60] == b'ARMd', 'kernel')
require(subprocess.check_output(['lz4', '-dc', out/'Image.lz4']) == image, 'LZ4 round trip')
require((out/'Image.lz4').stat().st_size == container['kernel_bytes'], 'lab container size')
with (out/'target/compatibility.tsv').open() as f:
    rows = list(csv.DictReader(f, delimiter='\t'))
require(len(rows) == 439 and all('module_layout' in r['crc_diff_names'].split(',') for r in rows),
        'unexpected old module ABI')
versions = runpy.run_path(str(Path(__file__).with_name('module-audit.py')))['versions']
exports = {line.split()[1]: int(line.split()[0], 16) for line in (out/'Module.symvers').read_text().splitlines()}
mods = sorted((out/'stage').rglob('*.ko'))
require(len(mods) == 110, 'installed module count')
kbase, = (out/'stage').rglob('mali_kbase.ko')
require(b'version=r38p1-01eac0 (UK version 1.18)\0' in kbase.read_bytes(), 'Kbase UK version')
mods.append(out/'zircon_touch_test.ko')
for mod in mods:
    data = mod.read_bytes()
    release, imports = versions(data)
    require(release == '6.12.52-zircon-r2', mod.name)
    require(data.endswith(b'~Module signature appended~\n'), mod.name+' missing signature trailer')
    require('module_layout' in imports and all(exports.get(k) == v for k, v in imports.items()), mod.name+' CRC')
for name in ('power-on', 'power-off', 'power-bad-fb', 'ramdisks'):
    log = (out/f'test/{name}.log').read_text()
    for line in ('INIT 6.12.52-zircon-r2', 'MT6886 EINT: 147 routes', 'LOADED /test-zram.ko',
                 'N16U_TEST ranges=19520x43392 contacts=2 release=ok crc=ok',
                 'MFG power not ready at 0x70', 'LOADED /test-mali_kbase.ko',
                 'LOADED /test-mali_mgm.ko', 'LOADED /test-mali_prot_alloc.ko',
                 'ZRAM_BYTES 0', 'INIT_DONE', 'reboot: Power down'):
        require(line in log, f'{name}: {line}')
    require(('FB_TEST 1220x2712 bpp=32 last_pixel=ok' in log) == (name != 'power-bad-fb'), 'fb')
    require(('BOUND mt6886-ufs-handoff' in log) == (name == 'power-on'), 'UFS handoff')
    require('Kernel panic' not in log and 'WARNING: CPU:' not in log, 'unexpected kernel error')
for invalid in (b'', bytes(32), b'\xd7\xb7\xab\x1e'+bytes(124)):
    try:
        table(invalid)
    except ValueError:
        continue
    raise ValueError('accepted malformed DT table')
print('PASS zircon image + DT hashes, 439 vendor ABI conflicts, new module CRC sets, four QEMU logs')
