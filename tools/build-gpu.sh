#!/usr/bin/env bash
# Build the r38p1 CSF modules against a completed zircon kernel build.
set -euo pipefail
port=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "${1:?kernel source}" && pwd)
out=$(cd "${2:?kernel output}" && pwd)
export ARCH=arm64
rev=96b14197159f477fcabb7978c558b689586f9838
repo=NothingOSS/android_kernel_modules_nothing_mt6886
archive=${3:-"$out/mt6886-$rev.tar.gz"}
if [[ ! -e $archive ]]; then
    curl -fL --retry 3 "https://codeload.github.com/$repo/tar.gz/$rev" -o "$archive.part"
    mv "$archive.part" "$archive"
fi
echo "e16c34764e784e4fbbc33aa2e0cde3e9be43e895b0f6ab930357fc2d7472a3d6  $archive" | sha256sum -c -
work=$(mktemp -d "$out/mali.XXXXXXXX")
tar xzf "$archive" --strip-components=5 -C "$work" "android_kernel_modules_nothing_mt6886-$rev/gpu/gpu_mali/mali_valhall/mali-r38p1/drivers"
gpu=$work/drivers/gpu/arm/midgard
for aux in memory_group_manager protected_memory_allocator; do
    cp "$work/drivers/base/arm/$aux/$aux.c" "$gpu/"
done
patch -d "$gpu" -p1 --forward < "$port/patches/mali-r38p1.patch"
make -C "$src" O="$out" M="$gpu" -j"${JOBS:-7}" modules
make -C "$src" O="$out" M="$gpu" INSTALL_MOD_PATH="$out/stage" INSTALL_MOD_STRIP=1 modules_install
cp "$gpu/Module.symvers" "$out/mali.symvers"
