#!/usr/bin/env python3
"""Diskless checks of a built zircon 7.3 kernel; no Android firmware needed."""
import argparse
import re
import json
import tempfile
from pathlib import Path
import run


def quick(image, init, logs, crash=False):
    logs.mkdir(exist_ok=True,parents=True)
    run.VERSIONS['b']='7.3.2-zircon-early'
    kernel=image.read_bytes()
    run.require(kernel[56:60]==b'ARMd' and b'Linux version 7.3.2-zircon-early ' in kernel,
                'wrong kernel image')
    cases=['ufs-ready','bus-blocked','bad-fb','duplicate-eint','tee-no-smc']
    if crash:
        cases.append('init-exit')
    for case in cases:
        d=Path(tempfile.mkdtemp(prefix=case+'-',dir=logs.resolve()))
        run.trees(d)
        (d/'Image').write_bytes(kernel)
        (d/'init.cpio').write_bytes(run.cpio(init.read_bytes()))
        result=run.guest(d,'b','serial',case)
        log=(d/'serial.log').read_text(errors='replace')
        if result=='panic' and (d/'ramoops.bin').exists():
            recovered=run.guest(d,'b','readback','normal',restore=True)
            if case=='init-exit':
                run.require('Attempted to kill init' in log, 'unexpected panic source')
                run.require(recovered=='ok', 'readback guest failed')
                run.require(any('zircon_bootlog event=panic' in p.read_text()
                                for p in d.glob('pstore-dmesg-*.txt')), 'panic marker absent')
                result='ok'
        elif case=='init-exit':
            raise ValueError('expected panic with ramoops data')
        (d/'Image').unlink()
        (d/'init.cpio').unlink()
        run.require(result=='ok',f'{result}: see {d}')
        run.require('event=late_init phase=7' in log,'missing init marker')
        run.require(('MT6886 EINT: 147 routes' in log)==(case!='duplicate-eint'),'EINT')
        if case=='tee-no-smc':
            run.require('zircon-tee: no validated secure endpoint' in log, 'unsafe SMC probe')
        for i in range(8):
            capacity=374 if i<6 else 1024
            run.require(re.search(rf'CPU{i} package=\d+ capacity={capacity}(?!\d)',log),'CPU topology mismatch')
        (d/'state.json').write_text(json.dumps(dict(case=case,result=result,sha256=run.digest(kernel))))
        print('PASS',case,d,flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for name in ('image','init','logs'):
        p.add_argument(name,type=Path)
    p.add_argument('--crash',action='store_true',help='also test guest PID 1 failure and pstore')
    args=p.parse_args()
    quick(args.image,args.init,args.logs,args.crash)
