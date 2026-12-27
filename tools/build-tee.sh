#!/usr/bin/env bash
set -euo pipefail
port=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$1" && pwd)
out=$(cd "$2" && pwd)
export ARCH=arm64
grep -qx CONFIG_OPTEE=m "$out/.config"
grep -qx CONFIG_TEE=m "$out/.config"
mkdir -p "$out/zircon-tee"
cp "$port"/mt6886-tee/{Kbuild,zircon_tee.c} "$out/zircon-tee/"
make -C "$src" O="$out" M="$out/zircon-tee" modules
make -C "$src" O="$out" M="$out/zircon-tee" INSTALL_MOD_PATH="$out/stage" INSTALL_MOD_STRIP=1 modules_install
