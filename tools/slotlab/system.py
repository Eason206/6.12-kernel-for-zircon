#!/usr/bin/env python3
"""Android first-stage test for a prepared local, signed QEMU disk snapshot."""
import argparse
import json
import struct
import subprocess as sp
import tempfile
from pathlib import Path
import os
# Original 32-bit vendor processes require AArch32 emulation.
os.environ['SLOTLAB_ACCEL']='tcg'
import run


def test(images, disk, stock, init, avbtool, output):
    output.mkdir(exist_ok=True,parents=True)
    d=Path(tempfile.mkdtemp(dir=output.resolve(),prefix='system73-'))
    print(d,flush=True)
    run.trees(d)
    original=stock.read_bytes()
    run.extract(original,'a')
    (d/'boot_a').write_bytes(original)
    boot=(images/'boot.img').read_bytes()
    n=struct.unpack_from('<I',boot,8)[0]
    kernel=sp.check_output(['lz4','-dc'],input=boot[4096:4096+n])
    run.require(b'Linux version 7.3.2-zircon-early ' in kernel,'unexpected kernel')
    (d/'Image').write_bytes(kernel)
    vendor=(images/'vendor_boot.img').read_bytes()
    generic=(images/'init_boot.img').read_bytes()
    rd=vendor[4096:4096+struct.unpack_from('<I',vendor,24)[0]]
    rd+=generic[4096:4096+struct.unpack_from('<I',generic,12)[0]]
    (d/'init.cpio').write_bytes(rd)
    digest=sp.check_output(['python3',avbtool,'calculate_vbmeta_digest',
                            '--image',images/'vbmeta.img','--hash_algorithm','sha256'],text=True).strip()
    run.require(len(digest)==64 and int(digest,16)>0,'invalid AVB digest')
    size=0
    for name in ('vbmeta','boot','vbmeta_vendor','vbmeta_system'):
        data=(images/(name+'.img')).read_bytes()
        off=struct.unpack_from('>Q',data,len(data)-44)[0] if name=='boot' else 0
        run.require(data[off:off+4]==b'AVB0' and struct.unpack_from('>I',data,off+120)[0]==0,
                    'invalid header or verification disabled')
        size+=256+sum(struct.unpack_from('>QQ',data,off+12))
    avb=f'androidboot.vbmeta.hash_alg=sha256 androidboot.vbmeta.size={size} androidboot.vbmeta.digest={digest}'
    result=run.guest(d,'a','android','android',disk=disk,avb=avb)
    log=(d/'android.log').read_text(errors='replace')
    (d/'init.cpio').write_bytes(run.cpio(init.read_bytes()))
    records=(d/'ramoops.bin').exists()
    state=dict(result=result, kernel=run.digest(kernel),verity_tables=log.count('Built verity table:'),
               first_stage='init first stage started!' in log,second_stage='init second stage started!' in log,
               storage=os.getenv('SLOTLAB_DISK','virtio'),
               vold_process="started service 'vold' has pid" in log,
               vold_ready='VoldNativeService::start() completed OK' in log,
               boot_hal_starts=log.count("started service 'vendor.boot-hal-1-2' has pid"),
               boot_hal_exits=log.count("Service 'vendor.boot-hal-1-2' (pid"),
               metadata_denial=any('hal_bootctl_default' in row and 'unlabeled' in row
                                   for row in log.splitlines()),
               tee_device_missing='failed to find an TEE supplicant device' in log,
               boot_hal_hidl='Using HIDL version 1.2 of IBootControl' in log,
               apex_bootstrap='apexd-bootstrap: Activated 5 packages' in log,
               keystore_wait='Waited one second for android.system.keystore2' in log,
               zygote_started="started service 'zygote' has pid" in log,
               surfaceflinger_started="started service 'surfaceflinger' has pid" in log,
               keymint_failure='Failed to init to mitee keymint' in log,
               fallback=run.boot(d,'a','recovery','normal',restore=records),
               desktop_verified=False, device_verified=False)
    state['pstore']=[p.name for p in d.glob('pstore-*.txt')]
    print(state)
    (d/'state.json').write_text(json.dumps(state,indent=2)+'\n')
    for name in ('Image','boot_a','init.cpio'):
        (d/name).unlink()
    run.require(state['fallback']=='ok','recovery failed')
    if result=='panic':
        run.require(state['pstore'],'no pstore records')
    run.require(state['second_stage'],'did not reach Android second stage')


if __name__ == '__main__':
    ap=argparse.ArgumentParser()
    for n in ('images','disk','stock','init','avbtool','output'):
        ap.add_argument(n,type=Path)
    test(**vars(ap.parse_args()))
