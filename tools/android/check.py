#!/usr/bin/env python3
"""Check boot payload identity, module ABI and Android init progress in a local VM."""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess as sp
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from board import cpio, require, sha, unpack


def check(stage, build, ramdisk, logfile, firmware):
    boot = (stage/'boot.img').read_bytes()
    size, ram = struct.unpack_from('<II', boot, 8)
    require(boot[:8] == b'ANDROID!' and not ram and boot[-64:-60] == b'AVBf', 'boot format')
    kernel = sp.check_output(['lz4', '-dc'], input=boot[4096:4096+size])
    require(kernel == (build/'Image').read_bytes(), 'VM kernel mismatch')
    _, vendor = unpack((stage/'vendor_boot.img').read_bytes())
    init = (stage/'init_boot.img').read_bytes()
    generic = init[4096:4096+struct.unpack_from('<I',init,12)[0]]
    require(vendor + generic == ramdisk.read_bytes(), 'VM initrd mismatch')
    data = sp.check_output(['lz4', '-dc'], input=vendor)
    mods = {Path(k).name: v for k,v in cpio(data) if k.endswith('.ko')}
    for name, blob in mods.items():
        src, = (build/'stage').rglob(name)
        require(blob == src.read_bytes(), 'driver mismatch '+name)
    require(b'version=r38p1-01eac0 (UK version 1.18)\0' in mods['mali_kbase.ko'], 'Kbase interface')
    fw = firmware.read_bytes()
    require(len(fw)>=20 and fw[:4]==bytes.fromhex('6e3af1c3') and fw[5]==0 and
            20 <= struct.unpack_from('<I',fw,16)[0] <= len(fw), 'CSF header')
    log = logfile.read_text(errors='replace')
    for m in mods:
        require('Loaded kernel module /lib/modules/'+m in log, 'insmod failed '+m)
    for marker in ('init first stage started!', 'init second stage started!',
                   'VoldNativeService::start() completed OK'):
        require(marker in log, marker)
    require('Failed to insmod' not in log and 'module section size must match' not in log,
            'incompatible modules')
    require(re.search('boringssl_self_test32_vendor.*exited with status 0',log), '32-bit vendor test')
    tables = log.count('Built verity table:')
    require(tables == 9, 'missing verity tables')
    print(json.dumps(dict(kernel_sha256=sha(kernel), modules=sorted(mods), verity_tables=tables,
                          firmware_header_version=f'{fw[5]}.{fw[4]}', firmware_sha256=sha(fw),
                          android_second_stage=True, vold_started=True,
                          keymint_failure='Failed to init to mitee keymint' in log,
                          boot_hal_failure=bool(re.search('boot-hal-1-2.*exited with status 1',log)),
                          desktop_verified=False, gpu_render_verified=False,
                          physical_device_tested=False),indent=2))


if __name__ == '__main__':
    ap=argparse.ArgumentParser()
    for name in ('stage','build','ramdisk','logfile','firmware'):
        ap.add_argument(name,type=Path)
    check(**vars(ap.parse_args()))
