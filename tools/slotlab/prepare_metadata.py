#!/usr/bin/env python3
"""Copy the lab UFS image and replace only its known, empty metadata fixture."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import zlib

from run import require

EMPTY = 'c40845a631607c67e99ddaa730414b76ed859f767413ae42ab05608a0ca0f948'


def prepare(source, fresh, dest):
    for path in (source,fresh):
        require(path.is_file() and not path.is_symlink(),'regular files only')
    require(fresh.stat().st_size == 128 << 20,'expected 128 MiB')
    with source.open('rb') as f:
        f.seek(4096)
        hdr = bytearray(f.read(92))
        crc, = struct.unpack_from('<I',hdr,16)
        struct.pack_into('<I',hdr,16,0)
        require(hdr[:8]==b'EFI PART' and zlib.crc32(hdr)==crc, 'not a 4 KiB GPT image')
        f.seek(8192)
        table=f.read(16384)
        require(struct.unpack_from('<QIII',hdr,72)==(2,128,128,zlib.crc32(table)),'invalid GPT')
        start,end,name=struct.unpack_from('<QQ8x72s',table,10*128+32)
        require(name.decode('utf-16le').rstrip(chr(0))=='metadata' and end-start+1==32768,
                'wrong lab layout')
        f.seek(start*4096)
        require(hashlib.sha256(f.read(128 << 20)).hexdigest()==EMPTY,
                'not the original empty simulation fixture')
        f.seek(0)
        with dest.open('xb') as out:
            shutil.copyfileobj(f,out,4<<20)
            out.seek(start*4096)
            with fresh.open('rb') as src:
                shutil.copyfileobj(src,out,4<<20)


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    for key in ('source','fresh','dest'):
        ap.add_argument(key,type=Path)
    prepare(**vars(ap.parse_args()))
