#!/usr/bin/env python3
"""QEMU only. No host drives, phone, network or flash commands."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess as sp
import tempfile
import time

BASE = 'abb3c5c5d6e77977461a6b184c4e14dcf79438d2b47fd55b34995481112543b4'


PINNED = {
    'stable': BASE,
    'virt-zircon.dts': '52c83dce5e402100eba605209d3023ffddf23364c58386c4ae328c4764ccb8c1',
    'candidate': 'd0deaa71b186053679fcfb748472989f39b293ab6b9d2347001b3349e3ed201b',
    'test.cpio': '69fdb20149c4a27ddaa3326ea9bbae056b6ebad5a0d2adb7cc7b42d9cca9c48b',
    'test.dtb': '4b68e02672859bd19e2188f3a6a29a2a71595475ca17f0e800ea87fa63ec2907',
}


def persist(path, value):
    with tempfile.NamedTemporaryFile(mode='w', dir=path.parent, delete=False) as f:
        json.dump(value, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name, path)
    fd = os.open(path.parent, os.O_RDONLY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def snapshot(root, dest, name):
    src = root/name
    if src.is_symlink() or not src.is_file() or src.stat().st_size > 40*1024*1024:
        raise ValueError('Invalid zircon input: '+name)
    data = src.read_bytes()
    if hashlib.sha256(data).hexdigest() != PINNED[name]:
        raise ValueError('Unexpected zircon MT4 payload: '+name)
    (dest/name).write_bytes(data)


def trial(root, fault):
    # Limit this runner to the exact MT6886 QEMU fixture; no physical targets.
    with (root/'.trial.lock').open('a') as lock, tempfile.TemporaryDirectory() as temp:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return run_locked(root, fault, Path(temp))


def run_locked(root, fault, cache):
    root = root.resolve()
    logs = root/'logs'
    logs.mkdir(exist_ok=True, mode=0o700)
    run = Path(tempfile.mkdtemp(prefix=f'{fault}-', dir=logs))
    print('Logs:', run, flush=True)
    pending = root/'.restore-pending'
    recovering = pending.is_symlink() or pending.exists()
    state = dict(device='zircon', soc='MT6886', target='QEMU only',
                 next_boot='stable', remaining=0, test=fault)
    for name in ('stable', 'test.cpio', 'test.dtb', 'virt-zircon.dts'):
        snapshot(root, cache, name)
    if not recovering:
        snapshot(root, cache, 'candidate')
    dt = cache/'test.dtb'
    accel = os.getenv('ACCEL','hvf' if platform.system()=='Darwin' and platform.machine()=='arm64' else 'tcg')
    if accel not in ('hvf','tcg'):
        raise ValueError('Expected hvf or tcg')
    if accel == 'tcg':
        # HVF and TCG can expose different GIC versions.
        sp.run(['qemu-system-aarch64','-machine',f'virt,dumpdtb={cache}/virt.dtb',
                '-accel','tcg','-cpu','max','-smp','2','-m','1G','-nodefaults',
                '-display','none','-nic','none'],check=True,timeout=10)
        sp.run(['dtc','-q','-@','-I','dts','-O','dtb','-o',cache/'overlay.dtbo',
                cache/'virt-zircon.dts'],check=True)
        sp.run(['fdtoverlay','-i',cache/'virt.dtb','-o',dt,cache/'overlay.dtbo'],check=True)
    compat = sp.check_output(['fdtget',dt,'/','compatible'], text=True).split()
    if compat != ['linux,dummy-virt', 'mediatek,MT6886']:
        raise ValueError('Wrong QEMU board')
    node = '/reserved-memory/ramoops@71000000'
    sp.run(['fdtput','-c',dt,node],check=True)
    sp.run(['fdtput','-t','s',dt,node,'compatible','ramoops'],check=True)
    for key,val in [('reg','0 71000000 0 100000'),('record-size','40000'),('console-size','40000')]:
        sp.run(['fdtput','-t','x',dt,node,key,*val.split()],check=True)
    def boot(label, kernel, mode):
        serial = run/(label+'.log')
        args = ['qemu-system-aarch64','-machine','virt','-accel',accel,
                '-cpu','host' if accel=='hvf' else 'max','-m','1G','-smp','2',
                '-nodefaults','-nic','none','-display','none','-no-reboot',
                '-monitor','stdio','-serial','file:'+serial.name,'-kernel',cache/kernel,
                '-dtb',dt,'-append','console=ttyAMA0 panic=0 rdinit=/zircon-test loglevel=7']
        if mode!='panic':
            args += ['-initrd',cache/'test.cpio']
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
                checks = [b'INIT_DONE', b'N16U_TEST ranges=19520x43392 contacts=2 release=ok crc=ok',
                          b'FB_TEST 1220x2712 bpp=32 last_pixel=ok', b'Power down',
                          b'BOUND mt6886-pinctrl', b'LOADED /test-mali_kbase.ko',
                          b'LOADED /test-zram.ko', b'ZRAM_BYTES 0']
                if any(x in data for x in (b'Kernel panic', b'BUG:', b'WARNING: CPU:', b'Oops:')):
                    return 'failed'
                if kernel == 'stable' and b'zircon_bootlog event=' in data:
                    return 'failed'
                if kernel=='candidate':
                    checks += [b'zircon_bootlog event=registered',b'zircon_bootlog event=late_init',
                               b'zircon_bootlog event=poweroff']
                return 'ok' if proc.returncode==0 and all(x in data for x in checks) else 'failed'
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()

    def report():
        persist(run/'state.json', state)

    def restore():
        state['fallback'] = boot('fallback','stable','normal')
        report()
        if state['fallback'] != 'ok':
            raise RuntimeError('MT3 recovery failed; no further candidate allowed')
        pending.unlink()

    if recovering:
        state['candidate'] = 'skipped-after-interruption'
        restore()
        print(state)
        return
    state['preflight'] = boot('preflight','stable','normal')
    report()
    if state['preflight'] != 'ok':
        raise RuntimeError('MT3 did not boot; refusing trial')
    persist(pending, state)
    try:
        state['candidate'] = boot('candidate','candidate',fault)
    except (OSError,sp.SubprocessError,KeyboardInterrupt) as err:
        state.update(candidate='failed',error=str(err))
    if state['candidate'] != 'ok':
        restore()
    else:
        pending.unlink()
    if (run/'ramoops.bin').exists():
        raw=(run/'ramoops.bin').read_bytes()
        state['panic_logged'] = b'zircon_bootlog event=panic' in raw
        text=raw[-0x40000+12:].strip(b'\0').decode(errors='replace')
        (run/'console-ramoops.txt').write_text(text)
    report()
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
