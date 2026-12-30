#!/usr/bin/env bash
# Standalone build for the previous MT3 kernel only.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
src=$(cd "$1" && pwd)
out=$(cd "$2" && pwd)
mod="$out/bootlog"
if grep -q ' zircon_late$' "$out/System.map"; then
    echo "Recorder already built into this kernel" >&2
    exit 1
fi
mkdir -p "$mod"
cp "$root/kernel/drivers/soc/mediatek/zircon_bootlog.c" "$mod/"
echo 'obj-m := zircon_bootlog.o' > "$mod/Kbuild"
make ARCH=arm64 -C "$src" O="$out" M="$mod" modules
"$out/scripts/sign-file" sha256 "$out/certs/signing_key.pem" "$out/certs/signing_key.x509" "$mod/zircon_bootlog.ko"
