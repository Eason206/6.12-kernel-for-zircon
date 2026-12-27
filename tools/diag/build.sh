#!/usr/bin/env bash
set -euo pipefail
port=$(cd "$(dirname "$0")/../.." && pwd)
src=$(cd "${1:?R2 patched source}" && pwd)
out=$(cd "${2:?R2 kernel output copy}" && pwd)
export ARCH=arm64 KBUILD_BUILD_USER=zircon KBUILD_BUILD_HOST=builder
test -f "$src/drivers/gpu/drm/tiny/zircon-lkfb.c"
test -f "$out/.config"
"${PROBE_CC:-${CROSS_COMPILE:-}gcc}" -Os -static -s -Wall -Wextra -Werror "$port/tools/diag/init.c" -o "$out/diag-init"
cat >"$out/diag.list" <<LIST
dir /dev 0755 0 0
dir /proc 0755 0 0
dir /sys 0755 0 0
nod /dev/console 0600 0 0 c 5 1
file /init $out/diag-init 0755 0 0
LIST
cd "$src"
scripts/config --file "$out/.config" --set-str LOCALVERSION "-zircon-diag1" \
  --set-str INITRAMFS_SOURCE "$out/diag.list" -e INITRAMFS_FORCE \
  -e INITRAMFS_COMPRESSION_NONE -d SCSI_UFS_MEDIATEK -d DRM_PANTHOR
make O="$out" olddefconfig
for key in INITRAMFS_FORCE DEVTMPFS ZIRCON_LKFB FB_DEVICE INPUT_EVDEV TOUCHSCREEN_GOODIX_BERLIN_SPI; do
  grep -qx "CONFIG_$key=y" "$out/.config"
done
grep -qx '# CONFIG_SCSI_UFS_MEDIATEK is not set' "$out/.config"
make O="$out" -j7 Image
cp "$out/arch/arm64/boot/Image" "$out/Image"
lz4 -l -12 -f "$out/Image" "$out/Image.lz4"
