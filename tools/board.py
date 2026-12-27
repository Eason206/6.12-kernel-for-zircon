#!/usr/bin/env python3
"""Read the zircon v4 image pair without extracting ramdisk paths to disk."""
import argparse
import hashlib
import json
import re
import struct
import subprocess
from pathlib import Path


def require(condition, why):
    if not condition:
        raise ValueError(why)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def table(data):
    require(len(data) >= 32, 'short Android DT table')
    magic, size, hdr, entry, count, off, _, ver = struct.unpack_from('>8I', data)
    require(magic == 0xd7b7ab1e and ver == 0 and hdr == 32 and entry == 32,
            'expected a v0 Android DT table')
    require(count == 1 and hdr <= off and off + entry <= size <= len(data),
            'expected a single zircon entry')
    n, p = struct.unpack_from('>II', data, off)
    require(off + entry <= p and p + n <= size and n >= 40, 'invalid FDT bounds')
    require(struct.unpack_from('>II', data, p) == (0xd00dfeed, n), 'invalid FDT')
    return data[p:p+n]


def unpack(vb):
    require(vb[:8] == b'VNDRBOOT' and len(vb) >= 2128, 'missing v4 header')
    ver, page, _, _, n = struct.unpack_from('<5I', vb, 8)
    hdr, dt_size, _, _, tab, count, entry, _ = struct.unpack_from('<8I', vb, 2096)
    require((ver, page, hdr, tab, count, entry) == (4, 4096, 2128, 108, 1, 108),
            'unexpected zircon vendor_boot layout')
    align = lambda x: (x + page - 1) // page * page
    p = page + align(n)
    t = p + align(dt_size)
    require(t + tab <= len(vb) and struct.unpack_from('<II', vb, t) == (n, 0),
            'invalid ramdisk table')
    return table(vb[p:p+dt_size]), vb[page:page+n]


def cpio(data):
    p = 0
    while p < len(data):
        require(data[p:p+6] in (b'070701', b'070702'), 'bad newc header')
        n = int(data[p+94:p+102], 16)
        size = int(data[p+54:p+62], 16)
        p += 110
        require(n and data[p+n-1:p+n] == b'\0', 'invalid entry name')
        name = data[p:p+n-1].decode()
        p = (p+n+3) & ~3
        require(p + size <= len(data), 'short ramdisk')
        if name == 'TRAILER!!!':
            return
        yield name, data[p:p+size]
        p = (p+size+3) & ~3
    raise ValueError('missing newc trailer')


def inspect(vendor, overlay, out):
    out.mkdir(parents=True, exist_ok=True)
    base, ram = unpack(vendor)
    dtbo = table(overlay)
    (out/'mt6886.dtb').write_bytes(base)
    (out/'zircon.dtbo').write_bytes(dtbo)
    subprocess.run(['fdtoverlay', '-i', out/'mt6886.dtb', '-o', out/'zircon.dtb',
                    out/'zircon.dtbo'], check=True)
    board = out/'zircon.dtb'

    def prop(node, key, fmt='s'):
        return subprocess.check_output(['fdtget', '-t', fmt, board, node, key],
                                       text=True).strip()
    def label(name):
        return prop('/__symbols__', name)

    require(prop('/', 'compatible') == 'mediatek,MT6886', 'unexpected SoC')
    require(prop(label('pio'), 'reg-names').split() ==
            'gpio iocfg_br iocfg_lb iocfg_bm iocfg_bl iocfg_lc iocfg_rc iocfg_rt'.split(),
            'unexpected GPIO banks')
    require(prop(label('pio'), 'gpio-ranges', 'u').split()[1:] == ['0','0','203'],
            'unexpected GPIO count')
    touch = label('spi3') + '/N16U-touch@0'
    panel = label('dsi0') + '/panel1@0'
    gpu = label('mali')
    require(prop(touch, 'compatible') == 'goodix,9916r-spi'
            and prop(label('spi3'), 'compatible') == 'mediatek,mt6985-spi',
            'unexpected SPI controller or touch sensor')
    require(prop(touch, 'iovdd-supply', 'u') == prop(label('mt6368_vibr'), 'phandle', 'u'),
            'unexpected touch rail')
    require(prop(touch, 'goodix,irq-flags', 'u') == '2' and
            prop(touch, 'interrupt-parent', 'u') == prop(label('pio'), 'phandle', 'u'),
            'unexpected touch interrupt')
    for key, pin in [('goodix,reset-gpio', '1'), ('goodix,irq-gpio', '96'),
                     ('goodix,avdd-gpio', '132')]:
        require(prop(touch, key, 'u').split()[:2] == [prop(label('pio'), 'phandle', 'u'), pin],
                'unexpected N16U GPIO')
    require(prop(panel, 'compatible') == 'n16u_42_02_0a_dsc_vdo,lcm'
            and [prop(touch, 'goodix,panel-max-'+axis, 'u') for axis in 'xy'] == ['1220','2712'],
            'unexpected panel')
    require(prop(gpu, 'compatible').split() == ['mediatek,mali','arm,mali-valhall']
            and prop(gpu, 'interrupt-names').split() == ['GPU','MMU','JOB','EVENT']
            and prop(gpu, 'protected-memory-allocator', 'u') ==
                prop(label('gpu_protected_memory_allocator'), 'phandle', 'u'),
            'unexpected Mali resources')
    ufs = label('ufshci')
    require(prop(ufs, 'compatible') == 'mediatek,mt8183-ufshci', 'unexpected UFS')
    clocks = list(map(int, prop(ufs, 'clocks', 'u').split()))
    providers = {int(prop(label(k), 'phandle', 'u')): k for k in
                 ('topckgen_clk','ufscfg_ao_clk','ufscfg_pdn_clk')}
    ids = [(providers[h], i) for h, i in zip(clocks[::2], clocks[1::2])]
    require(ids == [('ufscfg_ao_clk', i) for i in range(5)] +
                   [('ufscfg_pdn_clk', i) for i in range(2)] +
                   [('topckgen_clk', 33), ('topckgen_clk', 34)], 'UFS clock layout')
    require(prop(ufs, 'power-domains', 'u').split() ==
            [prop(label('scpsys'), 'phandle', 'u'), '2'], 'UFS domain')
    require(prop(ufs, 'vcc-supply', 'u') == prop(label('mt6363_vemc'), 'phandle', 'u'),
            'UFS VCC supply')
    data = subprocess.run(['lz4', '-dc'], input=ram, stdout=subprocess.PIPE,
                          check=True).stdout
    modules, load, skyward = {}, [], False
    for name, blob in cpio(data):
        if name == 'skyward/system-init':
            skyward = True
        if name == 'lib/modules/modules.load':
            load = blob.decode().splitlines()
        if name.startswith('lib/modules/') and name.endswith('.ko'):
            def info(key):
                match = re.search(rb'(?:^|\x00)' + key + rb'=([^\x00]*)', blob)
                return match[1].decode() if match else ''
            modules[name.split('/')[-1]] = (sha(blob), info(b'vermagic'), info(b'depends'))
    require(modules and load, 'missing vendor modules')
    with (out/'modules.tsv').open('w') as f:
        print('module', 'load_order', 'sha256', 'vermagic', 'depends', sep='\t', file=f)
        for name, meta in sorted(modules.items()):
            print(name, load.index(name)+1 if name in load else '-', *meta, sep='\t', file=f)
    summary = dict(vendor_sha256=sha(vendor), dtbo_sha256=sha(overlay),
                   base_sha256=sha(base), merged_sha256=sha(board.read_bytes()),
                   ramdisk_bytes=len(ram), skyward=skyward, ko_count=len(modules),
                   load_count=len(load), missing_load=sorted(set(load)-set(modules)),
                   releases=sorted({v[1].split(' ')[0] for v in modules.values()}),
                   touch=touch, panel=panel, gpu=gpu, uart=label('uart0'), gpio=label('pio'), ufs=ufs, ufs_clocks=ids,
                   ufs_domain=prop(ufs, 'power-domains', 'u'), vcc=label('mt6363_vemc'))
    (out/'board.json').write_text(json.dumps(summary, indent=2)+'\n')
    return summary


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('vendor_boot', type=Path)
    ap.add_argument('dtbo', type=Path)
    ap.add_argument('output', type=Path)
    args = ap.parse_args()
    print(inspect(args.vendor_boot.read_bytes(), args.dtbo.read_bytes(), args.output))
