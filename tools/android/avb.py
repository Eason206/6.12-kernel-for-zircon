#!/usr/bin/env python3
"""Offline Android Verified Boot lab. No commands are sent to devices."""
from pathlib import Path
import argparse
import subprocess
import shutil
import sys


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('avbtool', type=Path)
    parser.add_argument('key', type=Path, help='private RSA4096 development key outside this tree')
    parser.add_argument('input', type=Path, help='unsigned image without AVB footer')
    parser.add_argument('output', type=Path, help='new directory, never overwrites inputs')
    parser.add_argument('--partition', choices=('boot','vendor_boot','vendor_dlkm'), default='boot')
    opt = parser.parse_args()
    folder = opt.output.resolve()
    key = opt.key.resolve(strict=True)
    if key.stat().st_mode & 0o077 or folder in key.parents:
        parser.error('use a private 0600 key outside the output directory')
    folder.mkdir(parents=True, exist_ok=False)
    part = opt.partition
    image = folder / (part + '.img')
    pub = folder / 'lab.pub.pem'
    def avb(*args):
        return subprocess.check_output([sys.executable, opt.avbtool, *args], text=True)
    with opt.input.open('rb') as src:
        sig = src.read(8)
        src.seek(-64, 2)
        if src.read(4) == b'AVBf':
            parser.error('refusing to replace an existing footer')
        if part == 'vendor_dlkm':
            src.seek(1024)
            if src.read(4) != bytes.fromhex('e2e1f5e0'):
                parser.error('expected a raw EROFS image')
        elif sig != {'boot':b'ANDROID!', 'vendor_boot':b'VNDRBOOT'}[part]:
            parser.error('unexpected input header')
    subprocess.run(['openssl','pkey','-in',key,'-pubout','-out',pub],check=True)
    avb('extract_public_key','--key',key,'--output',folder/'lab.avbpubkey')
    shutil.copyfile(opt.input, image)
    options = ['add_hashtree_footer','--do_not_generate_fec'] if part=='vendor_dlkm' else ['add_hash_footer']
    size = 27967488 if part=='vendor_dlkm' else 67108864
    avb(*options,'--partition_name',part,'--partition_size',str(size),
        '--key',key,'--algorithm','SHA256_RSA4096','--hash_algorithm','sha256','--image',image)
    info = avb('info_image','--image',image)
    if image.stat().st_size != size or 'SHA256_RSA4096' not in info:
        raise ValueError('unexpected image')
    (folder/'info.txt').write_text(info)
    verified = avb('verify_image','--image',image,'--key',pub)
    (folder/'verify.txt').write_text(verified)
    print(verified)
    print('Development key only. Device trust and boot have not been verified.')


if __name__=='__main__':
    main()
