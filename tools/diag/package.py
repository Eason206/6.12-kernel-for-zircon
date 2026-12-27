#!/usr/bin/env python3
"""Build a local, unsigned, RAM-only v4 diagnostic candidate after offline checks."""
import argparse
import json
import os
import platform
from pathlib import Path
import runpy
import subprocess as sp
import sys
import tempfile

tools = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(tools))
from board import unpack, sha, require, table
lab = runpy.run_path(str(tools/'boot-lab.py'))


def exercise(out, image, ram):
    accel = os.getenv('ACCEL', 'hvf' if platform.system() == 'Darwin' and
                      platform.machine() == 'arm64' else 'tcg')
    vm = ['qemu-system-aarch64', '-accel', accel, '-cpu',
          'max' if accel == 'tcg' else 'host', '-smp', '2', '-m', '1G',
          '-nodefaults', '-serial', 'stdio', '-nographic', '-no-reboot']
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        (d/'kernel').write_bytes(image)
        (d/'vendor-generic').write_bytes(ram)
        sp.run(vm+['-machine', f'virt,dumpdtb={d}/virt.dtb'], check=True)
        sp.run(['dtc', '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', d/'screen.dtbo',
                tools/'virt-zircon.dts'], check=True)
        sp.run(['fdtoverlay', '-i', d/'virt.dtb', '-o', d/'screen.dtb', d/'screen.dtbo'], check=True)
        for mode in ('standalone', 'external', 'headless'):
            cmd = vm+['-machine', 'virt', '-kernel', d/'kernel',
                      '-append', 'console=ttyAMA0 panic=-1 loglevel=7']
            if mode != 'headless':
                cmd += ['-dtb', d/'screen.dtb']
            if mode != 'standalone':
                cmd += ['-initrd', d/'vendor-generic']
            run = sp.run(cmd, stdout=sp.PIPE, stderr=sp.STDOUT, timeout=100)
            log = run.stdout.decode(errors='replace').replace('\r','')
            (out/f'{accel}-{mode}.log').write_text(log)
            for marker in ['Linux version 6.12.52-zircon-diag1 ', 'Run /init as init process',
                           'DIAG PID1 6.12 RAM ONLY', 'DIAG END POWER OFF', 'reboot: Power down']:
                require(marker in log, f'{mode}: missing {marker}')
            require(('DIAG FB 1220x2712' in log) == (mode != 'headless'), 'FB check '+mode)
            require(run.returncode == 0 and not any(x in log for x in
                    ['Kernel panic','BUG:', 'WARNING: CPU:', 'Oops:', 'Trying to unpack rootfs image as initramfs']),
                    'boot error '+mode)
            print('PASS',accel,mode,flush=True)


def main(images, out):
    config = (out/'.config').read_text().splitlines()
    for key in ('CONFIG_INITRAMFS_FORCE=y', 'CONFIG_INITRAMFS_COMPRESSION_NONE=y',
                '# CONFIG_SCSI_UFS_MEDIATEK is not set', 'CONFIG_ZIRCON_LKFB=y'):
        require(key in config, key)
    boot, vendor, init, overlay = (lab['read'](images,n) for n in
                                   ('boot','vendor_boot','init_boot','dtbo'))
    dtb, ram = unpack(vendor)
    table(overlay)
    _, length = lab['header'](init)
    require(0 < length <= len(init)-4096, 'generic ramdisk size')
    packed = bytes(lab['pack'](boot, (out/'Image.lz4').read_bytes()))
    size, rd = lab['header'](packed)
    require(rd == 0 and len(packed) < len(boot) and not any(packed[4096+size:]), 'layout')
    image = sp.check_output(['lz4', '-dc'], input=packed[4096:4096+size])
    require(image == (out/'Image').read_bytes() and image[56:60] == b'ARMd'
            and (out/'diag-init').read_bytes() in image, 'kernel/init mismatch')
    exercise(out, image, ram+init[4096:4096+length])
    path = out/'zircon-diag1-UNSIGNED-UNTESTED.img'
    with path.open('wb') as f:
        f.write(packed)
    (out/'manifest.json').write_text(json.dumps(dict(
        version='6.12.52-zircon-diag1', boot_sha256=sha(packed), boot_bytes=len(packed),
        dtb_sha256=sha(dtb), kernel_sha256=sha(image), input_sha256=lab['HASHES'],
        android_boot=False, device_tested=False, avb_signed=False), indent=2)+'\n')
    print(path,sha(packed))


if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('images',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    main(args.images,args.output)
