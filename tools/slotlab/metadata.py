#!/usr/bin/env python3
"""Label a freshly generated, empty QEMU-only /metadata volume."""
import argparse
from pathlib import Path
import shutil
import subprocess as sp
import tempfile

from run import cpio, require


def create(kernel, init, image):
    mkfs = shutil.which('make_f2fs') or shutil.which('mkfs.f2fs')
    require(mkfs and kernel.is_file() and init.is_file(), 'missing F2FS tool or boot inputs')
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        with (d/'blank.raw').open('xb') as f:
            f.truncate(128 << 20)
        sp.run([mkfs,'-f','-l','metadata','blank.raw'],cwd=d,check=True)
        (d/'init.cpio').write_bytes(cpio(init.read_bytes()))
        result = sp.run(['qemu-system-aarch64','-machine','virt','-accel','tcg',
                         '-cpu','max','-smp','2','-m','1G','-nodefaults','-nic','none',
                         '-display','none','-serial','stdio','-no-reboot',
                         '-kernel',kernel.resolve(),'-initrd','init.cpio','-append',
                         'console=ttyAMA0 panic=-1','-drive','file=blank.raw,format=raw,if=virtio'],
                        cwd=d,check=True,capture_output=True,timeout=60)
        require(b'ROOT u:object_r:metadata_file:s0' in result.stdout and
                b'Power down' in result.stdout and b'unmount:' not in result.stdout,
                'metadata labeling or clean shutdown not confirmed')
        with image.open('xb') as out, (d/'blank.raw').open('rb') as src:
            shutil.copyfileobj(src,out)
        print('PASS: fresh 128 MiB lab volume labeled u:object_r:metadata_file:s0')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    for name in ('kernel','init','image'):
        parser.add_argument(name,type=Path)
    create(**vars(parser.parse_args()))
