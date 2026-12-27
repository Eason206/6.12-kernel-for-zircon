#!/usr/bin/env python3
"""Create an unsigned boot v4 container and test its kernel under QEMU only."""
import argparse
import json
import platform
import struct
import subprocess as sp
import tempfile
from pathlib import Path

from board import require, unpack, sha, table

# Exact templates and test inputs. No base AVB signature is transferable.
HASHES = {
    'boot': 'd5419daea476a36d5bb6f9a6bc9d395a4252148f4e8479c99f78399d0c696a0f',
    'vendor_boot': 'f93c284360d31f0885cc538c021bdcfa5c4e6f45850528639fc9154a2aa1990e',
    'dtbo': 'bd436254b0a03579e6ed1fc9daa92ccf2b2e054c29cb85d6571daef3ce6307b2',
    'init_boot': '005be4d7b8426ff80f9259ba4a74af87a4bc30d0f44338b0ba587d2e3612341b',
}


def read(images, name):
    buf = (images/(name+'.img')).read_bytes()
    require(sha(buf) == HASHES[name], f'unexpected {name} image')
    return buf


def header(buf):
    require(buf[:8] == b'ANDROID!' and struct.unpack_from('<I', buf, 20)[0] == 1584
            and struct.unpack_from('<I', buf, 40)[0] == 4
            and struct.unpack_from('<I', buf, 1580)[0] == 0, 'expected v4 boot header')
    return struct.unpack_from('<II', buf, 8)


def pack(template, lz4):
    require(header(template)[1] == 0 and lz4[:4] == bytes.fromhex('02214c18'),
            'expected zircon kernel-only boot and legacy LZ4')
    require(4096 + len(lz4) <= len(template) - 65536, 'kernel exceeds partition')
    out = bytearray(template[:1584])
    struct.pack_into('<I', out, 8, len(lz4))
    out.extend(bytes(4096-len(out)))
    out.extend(lz4)
    out.extend(bytes(-len(out) % 4096))
    return out


def verify(images, out):
    require(images.resolve() != out.resolve(), 'use a separate lab directory')
    boot = pack(read(images, 'boot'), (out/'Image.lz4').read_bytes())
    testboot = out/'boot-v4-UNSIGNED-LAB.bin'
    testboot.write_bytes(boot)
    buf = testboot.read_bytes()
    size, rdsize = header(buf)
    require(rdsize == 0 and not any(buf[4096+size:]), 'unexpected content in boot container')
    image = sp.check_output(['lz4', '-dc'], input=buf[4096:4096+size])
    require(image[56:60] == b'ARMd' and image == (out/'Image').read_bytes(), 'Image mismatch')
    base, ram = unpack(read(images, 'vendor_boot'))
    require(base == (out/'target/mt6886.dtb').read_bytes(), 'wrong base')
    require(table(read(images, 'dtbo')) == (out/'target/zircon.dtbo').read_bytes(), 'wrong overlay')
    init = read(images, 'init_boot')
    _, n = header(init)
    # Android concatenates vendor and generic compressed ramdisks. Add only
    # a dedicated probe at the end. The QEMU command selects our own PID 1.
    test = (out/'test/test.cpio').read_bytes()
    merged = ram + init[4096:4096+n] + sp.check_output(['lz4', '-l', '-c'], input=test)
    accel = 'hvf' if platform.system() == 'Darwin' and platform.machine() == 'arm64' else 'tcg'
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp/'kernel').write_bytes(image)
        (tmp/'ram').write_bytes(merged)
        cmd = ['qemu-system-aarch64', '-machine', 'virt', '-accel', accel, '-m', '1G',
               '-smp', '2', '-cpu', 'host' if accel == 'hvf' else 'max',
               '-nodefaults', '-nographic', '-no-reboot', '-serial', 'stdio',
               '-kernel', tmp/'kernel', '-initrd', tmp/'ram', '-dtb', out/'test/test.dtb',
               '-append', 'console=ttyAMA0 rdinit=/zircon-test panic=-1 loglevel=7']
        res = sp.run(cmd, stdout=sp.PIPE, stderr=sp.STDOUT, timeout=120)
    log = res.stdout.decode(errors='replace').replace('\r', '')
    (out/'test/ramdisks.log').write_text(log)
    require(res.returncode == 0 and 'INIT_DONE' in log and 'RAMDISKS skyward=1046192 init=644608 modules=2885' in log
            and 'ZRAM_BYTES 0' in log and 'unpacking failed' not in log and 'Kernel panic' not in log, 'see test/ramdisks.log')
    result = dict(template_sha256=HASHES, unsigned_boot_bytes=len(buf), kernel_bytes=size,
                  image_sha256=sha(image), boot_sha256=sha(buf), vendor_bytes=len(ram),
                  generic_bytes=n, test='QEMU only, probe PID 1, no Android services')
    (out/'test/container.json').write_text(json.dumps(result, indent=2)+'\n')
    print('PASS kernel round trip and compressed vendor_boot + init_boot under QEMU')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('images', type=Path)
    ap.add_argument('out', type=Path)
    args = ap.parse_args()
    verify(args.images, args.out)
