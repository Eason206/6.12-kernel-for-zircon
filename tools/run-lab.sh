#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
for tool in python3 qemu-system-aarch64 dtc fdtoverlay fdtput; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
python3 - <<'PY'
import hashlib
from pathlib import Path
for line in Path('SHA256SUMS').read_text().splitlines():
    digest, name = line.split('  ',1)
    if hashlib.sha256(Path(name).read_bytes()).hexdigest() != digest:
        raise SystemExit(f'Checksum mismatch: {name}')
print('Local SHA-256 checks passed. Running QEMU without any phone connection.')
PY
python3 tools/qemu-test.py out/Image out/probe - logs
