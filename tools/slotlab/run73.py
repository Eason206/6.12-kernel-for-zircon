#!/usr/bin/env python3
"""Exercise a locally built 7.3 kernel against the stock zircon A image in QEMU."""
import argparse
import re
from pathlib import Path
import json
import runpy
import subprocess as sp
import tempfile
import sys

import run

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
bootlab = runpy.run_path(str(TOOLS/'boot-lab.py'))
boardcheck = runpy.run_path(str(TOOLS/'check-early.py'))


def signed_b(template, image, avbtool):
    # A disposable, per-run signing identity. No OEM key or real slot is used.
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        key, pub, boot = root/'lab.pem', root/'public.pem', root/'boot.img'
        sp.run(['openssl','genrsa','-out',key,'4096'], check=True)
        sp.run(['openssl','pkey','-in',key,'-pubout','-out',pub], check=True)
        compressed = sp.check_output(['lz4','-l','-c'],input=image)
        boot.write_bytes(bootlab['pack'](template,compressed))
        avb = [sys.executable, avbtool]
        sp.run(avb+['add_hash_footer','--partition_name','boot','--partition_size',
                    str(len(template)),'--key',key,'--algorithm','SHA256_RSA4096',
                    '--hash_algorithm','sha256','--image',boot], check=True)
        sp.run(avb+['verify_image','--key',pub,'--image',boot], check=True)
        return boot.read_bytes()


def main(args):
    for f in (args.stock,args.image,args.init,args.board,args.avbtool):
        run.require(f.is_file() and not f.is_symlink(),'regular files only: '+str(f))
    stock = args.stock.read_bytes()
    run.extract(stock,'a')
    image = args.image.read_bytes()
    info = boardcheck['check'](args.image,args.board)
    ver = '7.3.2-zircon-early'
    run.require(('Linux version '+ver+' ').encode() in image, 'wrong kernel version')
    new = signed_b(stock,image,args.avbtool)
    run.NEW = run.digest(new)
    run.KERNEL['b'] = run.digest(image)
    run.VERSIONS['b'] = ver
    run.require(run.extract(new,'b') == image, 'B changed during packing')
    args.out.mkdir(parents=True,exist_ok=True)
    folder = Path(tempfile.mkdtemp(dir=args.out.resolve(),prefix='zircon73-'))
    info.update(stock=run.STOCK, candidate=run.NEW, version=ver, board='zircon',
                accel=run.ACCEL, validation='virtual slots only')
    (folder/'inputs.json').write_text(json.dumps(info,indent=2)+'\n')
    print(folder,flush=True)
    if args.stock_android:
        if run.ACCEL != 'tcg':
            raise ValueError('Set SLOTLAB_ACCEL=tcg for vendor Android userspace')
        import android
        with tempfile.TemporaryDirectory() as tmp:
            image_file=Path(tmp)/'virtual-B'
            image_file.write_bytes(new)
            android.experiment(argparse.Namespace(images=args.stock.parent,new=image_file,
                                                 init=args.init,out=folder,slot='b'))
        return
    init=args.init.read_bytes()
    for case in args.case or run.SCENARIOS:
        run.run(folder/case,case,stock,new,init)
        state=json.loads((folder/case/'state.json').read_text())
        if state['candidate']=='ok':
            log=(folder/case/'candidate.log').read_text()
            stages=['registered','postcore','arch','subsys','fs','device','late_init']
            for i,stage in enumerate(stages,1):
                run.require(f'event={stage} phase={i} ' in log, 'missing stage '+stage)
            for i in range(8):
                run.require(f'CPU{i} ' in log, 'CPU absent')
            run.require(('MT6886 EINT: 147 routes across 5 banks' in log)
                        == (case != 'duplicate-eint'), 'EINT route validation mismatch')
            for cpu in range(8):
                expected=374 if cpu < 6 else 1024
                run.require(re.search(rf'CPU{cpu} package=\d+ capacity={expected}(?!\d)',log), 'CPU capacity mismatch')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for name in ('stock','image','init','board','avbtool','out'):
        p.add_argument(name,type=Path)
    p.add_argument('--stock-android',action='store_true',
                   help='negative test with original incompatible 5.15 ramdisks, no system disk')
    p.add_argument('--case',action='append',choices=run.SCENARIOS)
    main(p.parse_args())
