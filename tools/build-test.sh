#!/usr/bin/env bash
set -euo pipefail
port=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "${1:?kernel source}" && pwd)
out=$(cd "${2:?kernel output}" && pwd)
export ARCH=arm64
mod="$out/fixture"
mkdir -p "$mod"
cp "$port/tools/touch-test/"{Kbuild,zircon_touch_test.c} "$mod/"
cp "$src/drivers/input/touchscreen/"{goodix_berlin_core.c,goodix_berlin.h} "$mod/"
make -C "$src" O="$out" M="$mod" modules
cp "$mod/zircon_touch_test.ko" "$out/zircon_touch_test.ko"
"$out/scripts/sign-file" sha256 "$out/certs/signing_key.pem" "$out/certs/signing_key.x509" "$out/zircon_touch_test.ko"
"${PROBE_CC:-${CROSS_COMPILE:-}gcc}" -static -Os -Wall -Wextra -Werror -o "$out/probe" "$port/tools/probe.c"
