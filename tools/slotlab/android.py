#!/usr/bin/env python3
"""Boot unmodified zircon Android first-stage ramdisks, with no physical disks."""
from pathlib import Path
import argparse
import json
import struct
import tempfile
import os
# Original 32-bit vendor processes require AArch32 emulation.
os.environ['SLOTLAB_ACCEL']='tcg'
import run

VENDOR='d9427bce88b3ce81c1d496f01f38a356d08575c4ea86a6f88941e68b8ee72634'
GENERIC='6aae083e6ea29d6eeb62de467804f6152687041c24133cc403111b3899988b66'


def pair(images):
    def get(name,sha,offset):
        path=images/(name+'.img')
        run.require(path.is_file() and not path.is_symlink(),'regular files only')
        blob=path.read_bytes()
        run.require(run.digest(blob)==sha,'wrong OS3.0.305.0.WNOCNXM '+name)
        length,=struct.unpack_from('<I',blob,offset)
        return blob[4096:4096+length]
    return get('vendor_boot',VENDOR,24)+get('init_boot',GENERIC,12)


def experiment(args):
    args.out.mkdir(parents=True,exist_ok=True)
    raw=pair(args.images)
    for slot,path in [('a',args.images/'boot.img'),('b',args.new)]:
        if args.slot and slot != args.slot:
            continue
        d=Path(tempfile.mkdtemp(dir=args.out.resolve(),prefix='android-'+slot+'-'))
        print(d,flush=True)
        run.trees(d)
        (d/'boot_a').write_bytes((args.images/'boot.img').read_bytes())
        if slot=='b':
            (d/'boot_b').write_bytes(path.read_bytes())
        (d/'init.cpio').write_bytes(raw)
        result=run.boot(d,slot,'android','android')
        log=(d/'android.log').read_text(errors='replace')
        state=dict(machine=run.MACHINE,slot=slot, boot=result, first_stage='init first stage started!' in log,
                   second_stage='init second stage started!' in log,
                   error=[line[:240] for line in log.splitlines() if any(t in line for t in
                          ('Failed to insmod','Kernel panic - not syncing','partition(s) not found',
                           'Failed to mount required','Failed to create devices'))][:10])
        (d/'init.cpio').write_bytes(run.cpio(args.init.read_bytes()))
        restore=(d/'ramoops.bin').is_file()
        state['recovery']=run.boot(d,'a','fallback',restore=restore)
        state['records']=[p.name for p in d.glob('pstore-*')]
        (d/'state.json').write_text(json.dumps(state,indent=2)+'\n')
        print(state,flush=True)
        for n in ('boot_a','boot_b','Image','init.cpio'):
            (d/n).unlink(missing_ok=True)
        run.require(state['recovery']=='ok','5.15 fallback failed')
        if result=='panic':
            run.require(state['records'],'panic with no pstore records')


if __name__=='__main__':
    cli=argparse.ArgumentParser()
    for key in ('images','new','init','out'):
        cli.add_argument(key,type=Path)
    cli.add_argument('--slot',choices=['a','b'])
    experiment(cli.parse_args())
