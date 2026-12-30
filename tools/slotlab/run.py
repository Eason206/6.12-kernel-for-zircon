#!/usr/bin/env python3
"""Offline zircon A/B exercise. Slots are regular files in a fresh directory."""
import argparse
import hashlib
import json
import os
import platform
import os
import platform
from pathlib import Path
import re
import struct
import subprocess as sp
import tempfile
import time

HERE = Path(__file__).resolve().parent
STOCK = 'd5419daea476a36d5bb6f9a6bc9d395a4252148f4e8479c99f78399d0c696a0f'
NEW = '039be45fa02373ee71870fe1b5977229b5db9e09adea7a6cc77c45ff8691e268'
KERNEL = {'a': '0dc73dcb7b296c176b0097471c2ba86f98dab4ccdb03ffdc0db48b614c5b4aa9',
          'b': 'd0deaa71b186053679fcfb748472989f39b293ab6b9d2347001b3349e3ed201b'}
VERSIONS = {'a':'5.15.194-android13-8-00038-g853eb7b6b965-ab15936612', 'b':'6.12.52-zircon-r2'}
SCENARIOS = ('upgrade','partial','corrupt','no-root','init-exit','hang','early-stop','bad-fb','no-store','ufs-ready','bus-blocked','duplicate-eint')


def require(condition, why):
    if not condition:
        raise ValueError(why)


def digest(blob):
    return hashlib.sha256(blob).hexdigest()


def cpio(binary):
    data = bytearray()
    def add(name, mode, payload=b'', major=0, minor=0):
        fields = (len(data)+1, mode, 0, 0, 1, 0, len(payload), 0, 0,
                  major, minor, len(name)+1, 0)
        data.extend(('070701'+''.join('%08x'%v for v in fields)+name+'\0').encode())
        data.extend(bytes(-len(data)%4))
        data.extend(payload)
        data.extend(bytes(-len(data)%4))
    for path in ('dev','proc','sys'):
        add(path, 0o40755)
    add('dev/console',0o20600,b'',5,1)
    add('init',0o100755,binary)
    add('TRAILER!!!',0)
    return data


def extract(image, slot):
    require(len(image)==67108864 and image[:8]==b'ANDROID!' and image[-64:-60]==b'AVBf',
            'incomplete partition')
    expected = STOCK if slot=='a' else NEW
    require(digest(image)==expected, 'unexpected boot digest')
    require(struct.unpack_from('<I',image,40)[0]==4, 'not boot v4')
    n,rd = struct.unpack_from('<II',image,8)
    require(n and not rd and n+4096<len(image), 'bad kernel layout')
    kernel=sp.check_output(['lz4','-dc'],input=image[4096:4096+n])
    require(kernel[56:60]==b'ARMd' and digest(kernel)==KERNEL[slot], 'unexpected kernel')
    return kernel


MACHINE='virt,gic-version=3'+(',virtualization=on' if os.getenv('SLOTLAB_EL2')=='1' else '')
ACCEL=os.getenv('SLOTLAB_ACCEL','hvf' if platform.system()=='Darwin' and
                platform.machine()=='arm64' and not os.getenv('SLOTLAB_EL2') else 'tcg')
require(ACCEL in ('hvf','tcg'),'Unsupported accelerator')
VM=['qemu-system-aarch64','-accel',ACCEL,'-cpu','host' if ACCEL=='hvf' else 'max','-smp','8','-m','2G',
    '-nodefaults','-display','none','-nic','none','-no-reboot']


def trees(d):
    sp.run(VM+['-machine',MACHINE+',dumpdtb=base.dtb'],cwd=d,check=True,timeout=15)
    sp.run(['dtc','-q','-@','-I','dts','-O','dtb','-o',d/'overlay',HERE/'virt-zircon.dts'],check=True)
    sp.run(['fdtoverlay','-i',d/'base.dtb','-o',d/'no-store.dtb',d/'overlay'],check=True)
    # Mirror the real zircon cpu-map and capacity hints, preserving QEMU MPIDRs.
    # This is not a cycle-accurate model of Cortex A55 or A78.
    dt=d/'no-store.dtb'
    sp.run(['fdtput','-r',dt,'/cpus/cpu-map'],check=True)
    for i in range(8):
        cpu='/cpus/cpu@'+str(i)
        phandle=sp.check_output(['fdtget','-t','u',dt,cpu,'phandle'],text=True).strip()
        cluster,core=(0,i) if i<6 else (1,i-6)
        sp.run(['fdtput','-t','u',dt,cpu,'capacity-dmips-mhz',
                '374' if cluster==0 else '1024'],check=True)
        sp.run(['fdtput','-p','-t','u',dt,f'/cpus/cpu-map/cluster{cluster}/core{core}',
                'cpu',phandle],check=True)
    # Keep the two registers inside the QEMU scratch reservation.
    # This models addressability only, not the actual watchdog or clock.
    if os.getenv('SLOTLAB_WDT') == '1':
        for name,addr,size,compat in [
                ('watchdog','70060000','100',['mediatek,mt6886-wdt','mediatek,mt6589-wdt','syscon','simple-mfd']),
                ('systimer','70061000','1000',['mediatek,mt6895-timer','mediatek,mt6765-timer'])]:
            node='/'+name+'@'+addr
            tree=d/'no-store.dtb'
            sp.run(['fdtput','-c',tree,node],check=True)
            sp.run(['fdtput','-t','s',tree,node,'compatible',*compat],check=True)
            sp.run(['fdtput','-t','x',tree,node,'reg','0',addr,'0',size],check=True)
    node='/reserved-memory/ramoops@71000000'
    tree=d/'normal.dtb'
    tree.write_bytes((d/'no-store.dtb').read_bytes())
    sp.run(['fdtput','-c',tree,node],check=True)
    sp.run(['fdtput','-t','s',tree,node,'compatible','ramoops'],check=True)
    for key,val in [('reg','0 71000000 0 100000'),('record-size','40000'),('console-size','40000')]:
        sp.run(['fdtput','-t','x',tree,node,key,*val.split()],check=True)
    bad=d/'bad-fb.dtb'
    bad.write_bytes(tree.read_bytes())
    sp.run(['fdtput','-t','x',bad,'/reserved-memory/framebuffer@72000000','reg',
            '0','72000000','0','800000'],check=True)


def boot(d, slot, tag, fault='normal', restore=False):
    image=(d/('boot_'+slot)).read_bytes()
    (d/'Image').write_bytes(extract(image,slot))
    return guest(d,slot,tag,fault,restore)


def guest(d, slot, tag, fault, restore=False, disk=None, avb=''):
    tree=fault if fault in ('no-store','bad-fb') else 'normal'
    serial=d/(tag+'.log')
    cmd=VM+['-machine',MACHINE,'-kernel','Image','-dtb',tree+'.dtb',
            '-serial','file:'+serial.name,'-monitor','stdio',
            '-append','console=ttyAMA0 panic=0 loglevel=7 androidboot.slot_suffix=_'+slot+
            {'init-exit':' slotlab.fail=userspace','hang':' slotlab.fail=hang'}.get(fault,'')]
    if fault in ('ufs-ready','bus-blocked'):
        values={0x70022e10:0xc000004d,0x70022e14:0xc000000d}
        if fault=='bus-blocked':
            values[0x70020220]=1<<7
        for address,value in values.items():
            cmd+=['-device',f'loader,addr={address:#x},data={value:#x},data-len=4']
    if fault=='duplicate-eint':
        bad=d/'duplicate.dtb'
        bad.write_bytes((d/'normal.dtb').read_bytes())
        route='/apirq@70030000'
        cells=sp.check_output(['fdtget','-t','u',bad,route,'mediatek,pins'],text=True).split()
        cells[4:8]=cells[:4]
        sp.run(['fdtput','-t','u',bad,route,'mediatek,pins',*cells],check=True)
        cmd[cmd.index('-dtb')+1]=bad.name
    if fault=='tee-no-smc':
        # Exercise the SMC guard with a synthetic N16U compatible and no EL3.
        panel='/slotlab-n16u'
        sp.run(['fdtput','-c',d/'normal.dtb',panel],check=True)
        sp.run(['fdtput','-t','s',d/'normal.dtb',panel,'compatible',
                'n16u_42_02_0a_dsc_vdo,lcm'],check=True)
    if fault=='android':
        cmd[-1] += ' androidboot.hardware=mt6886 androidboot.force_normal_boot=1 printk.devkmsg=on'
    if disk:
        require(fault=='android' and disk.is_file() and not disk.is_symlink(),
                'requires a local virtual disk file')
        require(',' not in str(disk.resolve()), 'unsupported path')
        cmd[-1]+=' androidboot.boot_devices=4010000000.pcie androidboot.veritymode=enforcing bdev_allow_write_mounted=1 '+avb
        cmd+=['-drive',f'file={disk.resolve()},format=raw,if=none,id=osdisk,snapshot=on']
        if os.getenv('SLOTLAB_DISK') == 'ufs':
            cmd+=['-device','ufs,id=ufs0,addr=1,serial=ZIRCONLAB']
            # The stock HAL references /dev/block/sdc. Add two volatile
            # placeholder LUs before the virtual user LUN, never host drives.
            for i in range(2):
                cmd+=['-blockdev',f'driver=null-co,node-name=aux{i},size=16777216',
                      '-device',f'ufs-lu,bus=ufs0,drive=aux{i},lun={i}']
            cmd+=['-device','ufs-lu,bus=ufs0,drive=osdisk,lun=2']
        else:
            cmd+=['-device','virtio-blk-pci,drive=osdisk,addr=1']
    if fault not in ('no-root','no-store'):
        cmd += ['-initrd','init.cpio']
    if fault=='early-stop':
        cmd+=['-S']
    if restore:
        cmd+=['-device','loader,file=ramoops.bin,addr=0x71000000,force-raw=on']
    deadline=time.monotonic()+(2 if fault=='early-stop' else 90 if disk else 60)
    # Android can request reboot before the monitor can save memory. A
    # VM-private RAM file allows reading the persistent area even on exit.
    if disk:
        cmd[cmd.index('-machine')+1] += ',memory-backend=labram'
        cmd += ['-object','memory-backend-file,id=labram,mem-path=memory.tmp,size=2G,share=on']
    try:
        status=observe(d,tag,fault,serial,cmd,restore,deadline,disk)
    finally:
        ram=d/'memory.tmp'
        if disk and ram.is_file():
            try:
                with ram.open('rb') as f:
                    f.seek(0x71000000 - 0x40000000)
                    memory=f.read(0x100000)
                if len(memory)==0x100000 and any(memory):
                    (d/'ramoops.bin').write_bytes(memory)
            finally:
                ram.unlink()
    if status:
        return status
    return parse_log(d,serial,slot,fault)


def observe(d,tag,fault,serial,cmd,restore,deadline,disk):
    with (d/(tag+'.monitor')).open('wb') as f, sp.Popen(
            cmd,cwd=d,stdin=sp.PIPE,stdout=f,stderr=f) as p:
        try:
            keymint_at = None
            while p.poll() is None:
                data=serial.read_bytes() if serial.exists() else b''
                if b'Kernel panic - not syncing' in data and not restore:
                    time.sleep(.5)
                    if fault!='no-store':
                        p.communicate(b'pmemsave 0x71000000 0x100000 "ramoops.bin"\nquit\n',timeout=8)
                    return 'panic'
                if b'INJECT stalled PID1' in data:
                    deadline=min(deadline,time.monotonic()+2)
                if disk and b'Kernel panic' not in data and b'init second stage started!' in data:
                    if b'boot_completed=1' in data:
                        return 'boot-completed-marker'
                    if b'Failed to init to mitee keymint' in data:
                        if keymint_at is None:
                            keymint_at = time.monotonic()
                        elif time.monotonic()-keymint_at >= 30:
                            return 'keymint-stalled'
                if time.monotonic()>deadline:
                    if (fault=='hang' and b'INJECT stalled PID1' in data) or disk:
                        p.communicate(b'pmemsave 0x71000000 0x100000 "ramoops.bin"\nquit\n',timeout=8)
                    return 'timeout'
                time.sleep(.08)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    if p.returncode:
        return 'failed'
    return None


def parse_log(d,serial,slot,fault):
    log=serial.read_text(errors='replace')
    # Extract only records actually read by PID 1 through the mounted pstore.
    records=re.compile(r'^PSTORE_BEGIN ([a-zA-Z0-9_-]+)\n(.*?)^PSTORE_END \1$',re.M|re.S)
    for name,body in records.findall(log):
        (d/('pstore-'+name+'.txt')).write_text(body)
    live=records.sub('',log)
    required=['SLOTLAB release='+VERSIONS[slot]+' page=4096 cpus=0-7',
              'SLOTLAB_OK','reboot: Power down']
    if slot=='b':
        required+=['zircon_bootlog event=late_init','zircon_bootlog event=poweroff']
        if fault=='duplicate-eint':
            required+=['external interrupts unavailable: -22']
        if fault=='bus-blocked':
            required+=['UFS power or bus handoff incomplete','UFS_HANDOFF_BOUND=0']
        if fault=='ufs-ready':
            required+=['UFS_HANDOFF_BOUND=1']
            require('UFS power or bus handoff incomplete' not in live,'unexpected UFS rejection')
        if fault=='bad-fb':
            required+=['no matching no-map framebuffer reservation']
            require('zircon-lkfb: N16U' not in live,'accepted invalid framebuffer')
        else:
            required+=['zircon-lkfb: N16U']
    if not all(s in live for s in required) or any(
            s in live for s in ['Kernel panic','Oops:', 'BUG:', 'WARNING: CPU:']):
        return 'failed'
    return 'ok'


def run(d,case,stock,new,init):
    d.mkdir(mode=0o700)
    trees(d)
    (d/'init.cpio').write_bytes(cpio(init))
    (d/'boot_a').write_bytes(stock)
    result=dict(scenario=case,device='zircon',machine=MACHINE,accel=ACCEL,active='a',trials=0)
    def save():
        tmp=d/'state.tmp'
        tmp.write_text(json.dumps(result,indent=2)+'\n')
        tmp.replace(d/'state.json')
    save()
    result['baseline']=boot(d,'a','baseline')
    save()
    require(result['baseline']=='ok','5.15 preflight failed')
    b=bytearray(new)
    if case=='partial':
        b=b[:len(b)//6]
    if case=='corrupt':
        b[8192]^=1
    with (d/'boot_b').open('xb') as dest:
        dest.write(b)
        dest.flush()
        os.fsync(dest.fileno())
    try:
        extract((d/'boot_b').read_bytes(),'b')
    except ValueError:
        result['candidate']='rejected'
    else:
        result['trials']=1
        save()  # A remains the default until all B health checks pass.
        try:
            result['candidate']=boot(d,'b','candidate',case)
        except (sp.SubprocessError,OSError,ValueError) as exc:
            result.update(candidate='failed',error=str(exc))
    if result['candidate']=='ok' and case=='upgrade':
        result['active']='b'
    else:
        save()
        restore=(d/'ramoops.bin').exists() and (d/'ramoops.bin').stat().st_size==1048576
        result['fallback']=boot(d,'a','fallback',restore=restore)
        result['pstore']=[f.name for f in sorted(d.glob('pstore-*.txt'))]
    save()
    print(result,flush=True)
    require(digest((d/'boot_a').read_bytes())==STOCK,'A was modified')
    require(result.get('fallback','ok')=='ok','fallback failed')
    expected={'partial':'rejected','corrupt':'rejected','no-root':'panic',
              'init-exit':'panic','no-store':'panic','hang':'timeout','early-stop':'timeout'}
    require(result['candidate']==expected.get(case,'ok'),'unexpected outcome')
    if result['candidate']=='panic':
        reason='Attempted to kill init' if case=='init-exit' else 'Unable to mount root fs'
        require(reason in (d/'candidate.log').read_text(errors='replace'),'wrong panic')
    if case in ('partial','corrupt'):
        require(not (d/'candidate.log').exists(),'booted a rejected image')
    if case in ('no-root','init-exit'):
        require(any('zircon_bootlog event=panic' in f.read_text() for f in d.glob('pstore-*')),
                'no panic marker read back through 5.15 pstore')
    if case=='hang':
        require(any('zircon_bootlog event=late_init' in f.read_text()
                    for f in d.glob('pstore-console-*')), 'no console before stall')
    if case=='early-stop':
        require((d/'candidate.log').stat().st_size==0,'unexpected output from stopped CPU')
    if case=='no-store':
        require(not result['pstore'], 'spurious persistent record')
    for path in ('boot_a','boot_b','Image','init.cpio'):
        (d/path).unlink()


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    for key in ('stock','new','init','out'):
        ap.add_argument(key,type=Path)
    ap.add_argument('--case',choices=SCENARIOS)
    args=ap.parse_args()
    for path in (args.stock,args.new,args.init):
        require(path.is_file() and not path.is_symlink(),'regular input files only')
    stock,new=args.stock.read_bytes(),args.new.read_bytes()
    extract(stock,'a')
    extract(new,'b')
    args.out.mkdir(exist_ok=True,parents=True)
    folder=Path(tempfile.mkdtemp(dir=args.out.resolve(),prefix='zircon-'))
    print(folder,flush=True)
    for case in ([args.case] if args.case else SCENARIOS):
        run(folder/case,case,stock,new,args.init.read_bytes())
