#!/usr/bin/env python3
"""Compare symbol versions without modifying or loading vendor modules."""
import argparse
import collections
import csv
import hashlib
import json
import struct
import subprocess
from pathlib import Path

from board import cpio, require, unpack


def sections(data):
    require(data[:6] == b'\x7fELF\x02\x01' and struct.unpack_from('<H', data, 18)[0] == 183,
            'expected ELF64 little-endian arm64 module')
    offset, = struct.unpack_from('<Q', data, 40)
    size, count, names = struct.unpack_from('<HHH', data, 58)
    require(size == 64 and names < count and offset+count*size <= len(data), 'section headers')

    def section(i):
        name, typ, _, _, pos, n = struct.unpack_from('<IIQQQQ', data, offset+i*size)
        if typ == 8:
            return name, b''
        require(pos+n <= len(data), 'invalid section size')
        return name, data[pos:pos+n]

    strings = section(names)[1]
    for i in range(count):
        off, content = section(i)
        yield strings[off:strings.index(0, off)], content


def versions(blob):
    sec = dict(sections(blob))
    ver = sec.get(b'__versions', b'')
    require(len(ver) % 64 == 0, 'unexpected modversion layout')
    imports = {name.split(b'\0')[0].decode(): crc
               for crc, name in struct.iter_unpack('<Q56s', ver)}
    info = dict(x.split('=', 1) for x in sec[b'.modinfo'].decode().split('\0') if '=' in x)
    return info['vermagic'].split()[0], imports


def stock(vendor, dlkm):
    ram = unpack(vendor.read_bytes())[1]
    content = subprocess.run(['lz4', '-dc'], input=ram, stdout=subprocess.PIPE, check=True).stdout
    for name, buf in cpio(content):
        if name.startswith('lib/modules/') and name.endswith('.ko'):
            yield 'vendor_boot', Path(name).name, buf
    if dlkm:
        mods = sorted(dlkm.glob('*.ko'))
        require(mods, 'supply the extracted vendor_dlkm/lib/modules directory')
        for file in mods:
            yield 'vendor_dlkm', file.name, file.read_bytes()


def audit(args):
    exports = {row[1]: int(row[0], 16) for row in
               (line.split() for line in args.symvers.read_text().splitlines())}
    stats = collections.Counter()
    absent, changed = collections.Counter(), collections.Counter()
    rows = []
    for part, name, blob in stock(args.vendor_boot, args.dlkm):
        release, imports = versions(blob)
        miss = sorted(imports.keys() - exports.keys())
        diff = sorted(k for k in imports.keys() & exports.keys() if imports[k] != exports[k])
        stats[part] += 1
        stats['versioned'] += bool(imports)
        stats['missing_export'] += bool(miss)
        stats['crc_difference'] += bool(diff)
        stats['layout_difference'] += 'module_layout' in diff
        stats['incompatible'] += bool(miss or diff)
        absent.update(miss)
        changed.update(diff)
        rows.append((part, name, release, hashlib.sha256(blob).hexdigest(), len(imports),
                     len(miss), len(diff), ','.join(miss), ','.join(diff)))
    args.out.mkdir(parents=True, exist_ok=True)
    with (args.out/'compatibility.tsv').open('w') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['partition', 'module', 'release', 'sha256', 'versioned_imports',
                    'not_exported', 'crc_diff', 'not_exported_names', 'crc_diff_names'])
        w.writerows(sorted(rows))
    result = dict(counts=dict(stats), exports=len(exports),
                  top_missing=absent.most_common(12), top_changed=changed.most_common(12))
    (args.out/'compatibility.json').write_text(json.dumps(result, indent=2)+'\n')
    print(dict(stats))


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('vendor_boot', type=Path)
    ap.add_argument('symvers', type=Path)
    ap.add_argument('out', type=Path)
    ap.add_argument('--dlkm', type=Path)
    audit(ap.parse_args())
