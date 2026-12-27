#!/usr/bin/env python3
"""Smoke test ARM64 boot and selected MT6886 probes in RAM. No physical I/O."""
import argparse
import os
import platform
import struct
import subprocess as sp
from pathlib import Path


def ramdisk(init, modules):
    buf = bytearray()

    def add(name, mode, blob=b'', major=0, minor=0):
        fields = [len(buf)+1, mode, 0, 0, 1, 0, len(blob), 0, 0, major, minor, len(name)+1, 0]
        buf.extend(('070701'+''.join('%08x' % n for n in fields)+name+'\0').encode())
        buf.extend(bytes(-len(buf) % 4))
        buf.extend(blob)
        buf.extend(bytes(-len(buf) % 4))
    for directory in ('dev', 'sys', 'proc'):
        add(directory, 0o040755)
    add('dev/console', 0o020600, major=5, minor=1)
    add('dev/fb0', 0o020600, major=29, minor=0)
    add('test-zircon_touch_test.ko', 0o100600, (modules.parent/'zircon_touch_test.ko').read_bytes())
    add('zircon-test', 0o100755, init)
    for mod in ('tee', 'optee', 'zircon_tee', 'zsmalloc', 'zram', 'mali_mgm', 'mali_prot_alloc', 'mali_kbase'):
        path, = modules.rglob(mod+'.ko')
        add('test-'+mod+'.ko', 0o600 | 0o100000, path.read_bytes())
    add('TRAILER!!!', 0)
    return buf


def fixture(board):
    def get(label, key, fmt='s'):
        def prop(node, propname, typ):
            return sp.check_output(['fdtget', '-t', typ, board, node, propname],
                                   text=True).strip()
        return prop(prop('/__symbols__', label, 's'), key, fmt)

    # Preserve vendor compatible strings, names and clock frequencies.
    # Never use phone register addresses on virt. Reserve scratch RAM instead.
    tag = struct.pack('<QIII', 0x72000000, 1, 6000, 0x1000000) + b'n16u_42_02_0a_dsc_vdo_lcm_drv\0'
    nodes = ['compatible = "linux,dummy-virt", "mediatek,MT6886";',
             'chosen { atag,videolfb = [' + tag.hex(' ') + ']; };',
             '''reserved-memory {
        #address-cells = <2>; #size-cells = <2>; ranges;
        framebuffer@72000000 {
            compatible = "mediatek,framebuffer";
            reg = <0 0x72000000 0 0x1000000>;
            no-map;
        };
        scratch@70000000 { reg = <0 0x70000000 0 0x100000>; no-map; };
    };''']
    for label in ('clk26m', 'clk13m', 'clk32k'):
        rate = int(get(label, 'clock-frequency', 'u'))
        nodes.append(f'{label} {{ compatible = "fixed-clock"; #clock-cells = <0>; clock-frequency = <{rate}>; }};')
    for i, label in enumerate(('apmixedsys_clk', 'topckgen_clk', 'pericfg_ao_clk',
                               'ufscfg_ao_clk', 'ufscfg_pdn_clk', 'vlp_cksys_clk')):
        compat = get(label, 'compatible').split()[0]
        addr = 0x70000000 + i * 4096
        nodes.append(f'''{label}: syscon@{addr:x} {{
            compatible = "{compat}", "syscon"; #clock-cells = <1>;
            reg = <0 0x{addr:x} 0 0x1000>;
        }};''')
    banks = ', '.join(f'"{s}"' for s in get('pio','reg-names').split())
    regs = ', '.join(f'<0 0x{0x70010000+i*4096:x} 0 0x1000>' for i in range(8))
    eint_regs = ', '.join(f'<0 0x{0x70030000+i*4096:x} 0 0x1000>' for i in range(5))
    routes = get('eint', 'mediatek,pins', 'u')
    nodes.append(f'''eint: apirq@70030000 {{
        compatible = "{get('eint','compatible')}"; reg = {eint_regs};
        interrupts = <0 94 4>;
        mediatek,instance-num = <5>; mediatek,total-pin-number = <243>;
        mediatek,pins = <{routes}>;
    }};
    pio: pinctrl@70010000 {{
        compatible = "{get('pio','compatible')}"; reg-names = {banks}; reg = {regs};
        interrupt-controller; #interrupt-cells = <2>; mediatek,eint = <&eint>;
        gpio-controller; #gpio-cells = <2>; gpio-ranges = <&pio 0 0 203>;
    }};
    vlpcfg: syscon@70020000 {{ compatible = "syscon"; reg = <0 0x70020000 0 0x1000>; }};
    infra: syscon@70021000 {{ compatible = "syscon"; reg = <0 0x70021000 0 0x1000>; }};
    power-controller@70040000 {{
        compatible = "mediatek,mt6886-gpusys", "syscon";
        reg = <0 0x70040000 0 0x1000>;
        infracfg = <&infra>;
    }};
    mali@70050000 {{
        compatible = "mediatek,mali", "arm,mali-valhall";
        reg = <0 0x70050000 0 0x1000>;
    }};
    power-controller@70022000 {{
        compatible = "{get('scpsys', 'compatible').split()[0]}", "syscon";
        reg = <0 0x70022000 0 0x1000>; #power-domain-cells = <1>;
        vlpcfg = <&vlpcfg>; infracfg = <&infra>; ufscfg-ao-bus = <&ufscfg_ao_clk>;
    }};''')
    return '/dts-v1/; /plugin/; &{/} {\n' + '\n'.join(nodes) + '\n};\n'


def run(kernel, probe, board, out):
    out.mkdir(parents=True, exist_ok=True)
    (out/'test.cpio').write_bytes(ramdisk(probe.read_bytes(), kernel.parent/"stage"))
    test_dts = (Path(__file__).with_name('virt-zircon.dts').read_text()
                if str(board) == '-' else fixture(board))
    (out/'test.dts').write_text(test_dts)
    accel = os.getenv('ACCEL', 'hvf' if platform.system() == 'Darwin' and
                      platform.machine() == 'arm64' else 'tcg')
    cpu = 'max' if accel == 'tcg' else 'host'
    vm = ['qemu-system-aarch64', '-accel', accel, '-cpu', cpu, '-m', '1G', '-smp', '2',
          '-nodefaults', '-nographic', '-serial', 'stdio', '-no-reboot']
    sp.run(vm+['-machine', f'virt,dumpdtb={out}/virt.dtb'], check=True)
    sp.run(['dtc', '-q', '-@', '-I', 'dts', '-O', 'dtb', '-o', out/'test.dtbo',
            out/'test.dts'], check=True)
    sp.run(['fdtoverlay', '-i', out/'virt.dtb', '-o', out/'test.dtb', out/'test.dtbo'],
           check=True)
    for mode in ('off', 'on', 'bad-fb'):
        tree = out/'test.dtb'
        if mode == 'bad-fb':
            tree = out/'bad-fb.dtb'
            tree.write_bytes((out/'test.dtb').read_bytes())
            sp.run(['fdtput', '-t', 'x', tree, '/reserved-memory/framebuffer@72000000',
                    'reg', '0', '72000000', '0', '00800000'], check=True)
        cmd = vm+['-machine', 'virt', '-kernel', kernel, '-dtb', tree,
                  '-initrd', out/'test.cpio', '-append',
                  'console=ttyAMA0 rdinit=/zircon-test earlycon=pl011,0x9000000 panic=-1 loglevel=7']
        values = {0x70000354: 0x100000}
        if mode == 'on':
            values.update({0x70022e10: 0xc000004d, 0x70022e14: 0xc000000d})
        for addr, data in values.items():
            cmd += ['-device', f'loader,addr={addr:#x},data={data:#x},data-len=4']
        res = sp.run(cmd, stdout=sp.PIPE, stderr=sp.STDOUT, timeout=100)
        log = res.stdout.decode(errors='replace').replace('\r', '')
        (out/f'power-{mode}.log').write_text(log)
        checks = ['INIT 6.12.', 'aarch64 page=4096', 'CPUS 0-1', 'INIT_DONE',
                  'BOUND mt6886-pinctrl', 'MT6886 EINT: 147 routes across 5 banks', 'BOUND mt6886-apmixed', 'BOUND mt6886-vlp',
                  'BOUND mt6886-topckgen', 'UART_HZ 26000000', 'UFS_HZ 26000000',
                  'MAINPLL_HZ 1664000000', 'LOADED /test-zsmalloc.ko',
                  'LOADED /test-zram.ko', 'ZRAM_BYTES 0',
                  'N16U_TEST ranges=19520x43392 contacts=2 release=ok crc=ok',
                  'FB_TEST 1220x2712 bpp=32 last_pixel=ok',
                  'LOADED /test-mali_mgm.ko', 'LOADED /test-mali_prot_alloc.ko',
                  'LOADED /test-tee.ko', 'LOADED /test-optee.ko',
                  'zircon-tee: no validated secure endpoint', 'LOADED /test-mali_kbase.ko', 'MFG power not ready at 0x70']
        if mode == 'on':
            checks += ['BOUND mt6886-ufs-handoff', 'UFS_PD on']
        else:
            checks += ['UFS power or bus handoff incomplete']
        if mode == 'bad-fb':
            checks.remove('FB_TEST 1220x2712 bpp=32 last_pixel=ok')
            checks.append('no matching no-map framebuffer reservation')
            if 'FB_TEST' in log or 'zircon-lkfb: N16U' in log:
                raise RuntimeError('accepted a mismatched framebuffer')
        missing = [key for key in checks if key not in log]
        if log.count('BOUND clk-mt6886-peri') != 3:
            missing.append('3 peripheral providers')
        if mode == 'off' and 'BOUND mt6886-ufs-handoff' in log:
            missing.append('reject unpowered handoff')
        if res.returncode or missing or any(err in log for err in
                                             ('Kernel panic', 'BUG:', 'Oops:', 'WARNING: CPU:')):
            raise RuntimeError(f'power={mode} rc={res.returncode} missing={missing} (see log)')
        print(f'PASS {mode} (QEMU only): PID1, GPIO, clocks, UFS, FB, Goodix, Kbase power guard')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    for name in ('kernel', 'probe', 'board', 'output'):
        ap.add_argument(name, type=Path)
    args = ap.parse_args()
    run(args.kernel, args.probe, args.board, args.output)
