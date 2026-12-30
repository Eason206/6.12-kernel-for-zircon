#!/usr/bin/env python3
"""Check zircon early driver wiring against a compiled Image and merged DTB."""
import argparse
import json
import subprocess
import zlib
from pathlib import Path

from board import require, sha


def check_routes(cells, irq):
    require(len(cells) % 4 == 0, 'incomplete EINT tuple')
    routes, used = {}, set()
    for line, bank, bit, debounce in zip(*[iter(cells)] * 4):
        require(0 <= line < 243 and 0 <= bank < 5 and 0 <= bit < 64, 'invalid EINT route')
        require(line not in routes and (bank, bit) not in used, 'duplicate EINT route')
        routes[line] = (bank, bit)
        used.add((bank, bit))
    require(irq == 215 and routes.get(irq) == (4, 16), 'unexpected PMIC virtual EINT')
    require(routes.get(96) == (1, 11), 'unexpected touch EINT')
    return len(routes)


def check(image, dt):
    def prop(node, key, kind='s'):
        return subprocess.check_output(['fdtget', '-t', kind, dt, node, key], text=True).strip()

    def cells(node, key):
        return list(map(int, prop(node, key, 'u').split()))

    def node(label):
        return prop('/__symbols__', label)

    require(prop('/', 'compatible') == 'mediatek,MT6886', 'wrong board')
    pio, eint, spmi = map(node, ('pio', 'eint', 'spmi'))
    require(cells(pio, 'gpio-ranges') == cells(pio, 'phandle') + [0, 0, 203], 'GPIO range')
    require(cells(pio, 'mediatek,eint') == cells(eint, 'phandle'), 'wrong EINT parent')
    require(cells(eint, 'mediatek,total-pin-number') == [243] and
            cells(eint, 'mediatek,instance-num') == [5], 'wrong EINT geometry')
    require(prop(spmi, 'interrupt-names').split() == ['rcs_irq', 'pmif_irq'], 'SPMI IRQ order')
    interrupts = cells(spmi, 'interrupts-extended')
    require(interrupts[:3] == cells(pio, 'phandle') + [215, 4], 'SPMI parent, line or type')
    touch = node('spi3') + '/N16U-touch@0'
    require(cells(touch, 'interrupt-parent') == cells(pio, 'phandle') and
            cells(touch, 'interrupts')[0] == 96, 'touch IRQ wiring')
    count = check_routes(cells(eint, 'mediatek,pins'), interrupts[1])
    data = image.read_bytes()
    require(data[56:60] == b'ARMd', 'expected uncompressed arm64 Image')
    start = data.index(b'IKCFG_ST\x1f\x8b') + 8
    cfg = dict(line.split('=', 1) for line in zlib.decompress(data[start:], 31).decode().splitlines()
               if line.startswith('CONFIG_') and '=' in line)
    early = ('PINCTRL_MT6886', 'COMMON_CLK_MT6886', 'MT6886_UFS_HANDOFF',
             'SCSI_UFS_MEDIATEK', 'SPI_MT65XX', 'TOUCHSCREEN_GOODIX_BERLIN_SPI', 'ZIRCON_LKFB')
    for key in early:
        require(cfg.get('CONFIG_' + key) == 'y', 'missing built-in '+key)
    return dict(image_sha256=sha(data), board_sha256=sha(dt.read_bytes()), routes=count,
                pmic_virtual_eint=215, touch_eint=96, built_in=early,
                tee=cfg.get('CONFIG_TEE', 'n'), optee=cfg.get('CONFIG_OPTEE', 'n'),
                hardware_verified=False)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('image', type=Path)
    ap.add_argument('dtb', type=Path)
    args = ap.parse_args()
    print(json.dumps(check(args.image, args.dtb), indent=2))
