#!/usr/bin/env python3
"""Make a new sparse 4 KiB GPT image for QEMU UFS from the 512-byte lab disk."""
import argparse
from pathlib import Path
import struct
import zlib


def convert(src, dst):
    if src.is_symlink() or not src.is_file():
        raise ValueError('only regular lab disk files are accepted')
    size = src.stat().st_size
    if size % 4096 or size < 1 << 20:
        raise ValueError('invalid image size')
    with src.open('rb') as f:
        mbr = bytearray(f.read(512))
        hdr = bytearray(f.read(92))
        f.seek(1024)
        table = bytearray(f.read(16384))
        if (hdr[:8] != b'EFI PART' or mbr[450] != 0xee or
            struct.unpack_from('<QIII', hdr, 72) != (2, 128, 128, zlib.crc32(table))):
            raise ValueError('unknown GPT format or bad table CRC')
        crc = struct.unpack_from('<I', hdr, 16)[0]
        struct.pack_into('<I', hdr, 16, 0)
        if zlib.crc32(hdr) != crc:
            raise ValueError('bad GPT header CRC')
        last = size // 4096 - 1
        end = 6
        names = set()
        for pos in range(0, len(table), 128):
            if not any(table[pos:pos+16]):
                continue
            a,b,name = struct.unpack_from('<QQ8x72s',table,pos+32)
            if a % 8 or (b+1) % 8 or a//8 < end or b < a or b//8 >= last-4:
                raise ValueError('unaligned, overlapping or unordered partition')
            names.add(name.decode('utf-16le').rstrip(chr(0)))
            struct.pack_into('<QQ', table, pos+32, a//8, b//8)
            end = b//8+1
        if not {'super','boot_a','metadata','userdata','vbmeta_a','misc','para'} <= names:
            raise ValueError('missing lab partitions')
        struct.pack_into('<I', mbr, 458, min(last,0xffffffff))
        def header(current,backup,start):
            h = hdr.copy()
            struct.pack_into('<QQQQ', h, 24, current, backup, 6, last-5)
            struct.pack_into('<Q', h, 72, start)
            struct.pack_into('<I', h, 88, zlib.crc32(table))
            struct.pack_into('<I', h, 16, zlib.crc32(h))
            return h
        with dst.open('xb') as out:
            out.write(mbr)
            out.seek(4096)
            out.write(header(1,last,2))
            out.seek(8192)
            out.write(table)
            start = 6*4096
            f.seek(start)
            out.seek(start)
            remain = (last-4)*4096-start
            while remain:
                block = f.read(min(4<<20,remain))
                if not block:
                    raise ValueError('short input')
                if block.count(0) == len(block):
                    out.seek(len(block),1)
                else:
                    out.write(block)
                remain -= len(block)
            out.write(table)
            out.write(header(last,1,last-4))
            out.truncate(size)


if __name__ == '__main__':
    p=argparse.ArgumentParser()
    p.add_argument('source', type=Path)
    p.add_argument('destination', type=Path)
    args=p.parse_args()
    convert(args.source,args.destination)
