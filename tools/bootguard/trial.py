#!/usr/bin/env python3
"""QEMU only. No host drives, phone, network or flash commands."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess as sp
import tempfile
import time

BASE = 'abb3c5c5d6e77977461a6b184c4e14dcf79438d2b47fd55b34995481112543b4'


def trial(root, fault):
    root = root.resolve()
    logs = root/'logs'
    logs.mkdir(exist_ok=True, mode=0o700)
    run = Path(tempfile.mkdtemp(prefix=f'{fault}-', dir=logs))
    print('Logs:', run, flush=True)
    def save(name, value):
        tmp = run/(name+'.tmp')
        tmp.write_text(json.dumps(value, indent=2)+'\n')
        tmp.replace(run/name)

    def valid_base():
        if hashlib.sha256((root/'stable').read_bytes()).hexdigest() != BASE:
            raise ValueError('MT3 fallback kernel hash mismatch')
    valid_base()
    dt = run/'trial.dtb'
    dt.write_bytes((root/'test.dtb').read_bytes())
    node = '/reserved-memory/ramoops@71000000'
    sp.run(['fdtput','-c',dt,node],check=True)
    sp.run(['fdtput','-t','s',dt,node,'compatible','ramoops'],check=True)
    for key,val in [('reg','0 71000000 0 100000'),('record-size','40000'),('console-size','40000')]:
        sp.run(['fdtput','-t','x',dt,node,key,*val.split()],check=True)
    accel = os.getenv('ACCEL','hvf' if platform.system()=='Darwin' and platform.machine()=='arm64' else 'tcg')
    def boot(label, kernel, mode):
        serial = run/(label+'.log')
        args = ['qemu-system-aarch64','-machine','virt','-accel',accel,
                '-cpu','host' if accel=='hvf' else 'max','-m','1G','-smp','2',
                '-nodefaults','-nic','none','-display','none','-no-reboot',
                '-monitor','stdio','-serial','file:'+serial.name,'-kernel',root/kernel,
                '-dtb',dt,'-append','console=ttyAMA0 panic=0 rdinit=/zircon-test loglevel=7']
        if mode!='panic':
            args += ['-initrd',root/'test.cpio']
        if mode=='timeout':
            args += ['-S']
        deadline = time.monotonic() + (2 if mode=='timeout' else 35)
        with sp.Popen(args,cwd=run,stdin=sp.PIPE,stdout=sp.DEVNULL,stderr=sp.STDOUT) as proc:
            try:
                while proc.poll() is None:
                    data = serial.read_bytes() if serial.exists() else b''
                    if b'Kernel panic' in data:
                        time.sleep(0.4)
                        proc.communicate(b'pmemsave 0x71000000 0x100000 "ramoops.bin"\nquit\n',timeout=5)
                        return 'panic'
                    if time.monotonic()>deadline:
                        return 'timeout'
                    time.sleep(.05)
                data = serial.read_bytes() if serial.exists() else b''
                checks = [b'INIT_DONE',b'N16U_TEST',b'FB_TEST',b'Power down']
                if kernel=='candidate':
                    checks += [b'zircon_bootlog event=registered',b'zircon_bootlog event=late_init',
                               b'zircon_bootlog event=poweroff']
                return 'ok' if proc.returncode==0 and all(x in data for x in checks) else 'failed'
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()

    # Consume the single trial before dispatch. Never retry a broken candidate.
    state = dict(next_boot='stable', remaining=0, test=fault)
    save('state.json',state)
    try:
        state['candidate'] = boot('candidate','candidate',fault)
    except (OSError,sp.SubprocessError) as err:
        state.update(candidate='failed',error=str(err))
    if state['candidate']!='ok':
        save('state.json',state)
        valid_base()
        state['fallback'] = boot('fallback','stable','normal')
    if (run/'ramoops.bin').exists():
        raw=(run/'ramoops.bin').read_bytes()
        state['panic_logged'] = b'zircon_bootlog event=panic' in raw
        text=raw[-0x40000+12:].strip(b'\0').decode(errors='replace')
        (run/'console-ramoops.txt').write_text(text)
    save('state.json',state)
    print(state)
    if (state['candidate'] != ('ok' if fault=='normal' else fault) or
        state.get('fallback','ok')!='ok' or (fault=='panic' and not state.get('panic_logged'))):
        raise SystemExit(1)


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('root',type=Path)
    ap.add_argument('scenario',choices=('normal','panic','timeout'))
    args=ap.parse_args()
    trial(args.root,args.scenario)
