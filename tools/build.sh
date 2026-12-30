#!/usr/bin/env bash
set -euo pipefail
port=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "${1:?supply an extracted android16-6.12 source tree}" && pwd)
out=$(mkdir -p "${2:-$port/out/build}" && cd "${2:-$port/out/build}" && pwd)
export ARCH=arm64 KBUILD_BUILD_USER=zircon KBUILD_BUILD_HOST=builder
cd "$src"
test "$(make -s kernelversion | cut -d. -f1,2)" = 6.12
test -f arch/arm64/configs/gki_defconfig
if ! patch --dry-run --silent -R -f -p1 < "$port/patches/banked-eint.patch" >/dev/null; then
    patch --forward -p1 < "$port/patches/banked-eint.patch"
fi
if ! patch --dry-run --silent -R -f -p1 < "$port/patches/n16u-touch.patch" >/dev/null; then
    patch --forward -p1 < "$port/patches/n16u-touch.patch"
fi
cp -R "$port/kernel/." .
append_once() {
    if ! grep -qxF "${2%%$'\n'*}" "$1"; then printf '\n%s\n' "$2" >> "$1"; fi
}
append_once drivers/clk/mediatek/Kconfig 'config COMMON_CLK_MT6886
	bool "MediaTek MT6886 clock controllers"
	depends on ARCH_MEDIATEK && OF
	select COMMON_CLK_MEDIATEK
	select MFD_SYSCON'
append_once drivers/clk/mediatek/Makefile 'obj-$(CONFIG_COMMON_CLK_MT6886) += clk-mt6886.o clk-mt6886-peri.o clk-mt6886-apmixed.o'
append_once drivers/pinctrl/mediatek/Kconfig 'config PINCTRL_MT6886
	bool "MediaTek MT6886 GPIO and pin control"
	depends on ARCH_MEDIATEK && OF
	select PINCTRL_MTK_PARIS'
append_once drivers/pinctrl/mediatek/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += pinctrl-mt6886.o'
append_once drivers/pmdomain/mediatek/Kconfig 'config MT6886_UFS_HANDOFF
	bool "MT6886 firmware power handoff for early UFS bring-up"
	depends on ARCH_MEDIATEK && PM_GENERIC_DOMAINS_OF && SPMI=y && REGULATOR
	select MFD_SYSCON'
append_once drivers/pmdomain/mediatek/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6886-ufs.o'
append_once drivers/spmi/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6886-pmif.o'
append_once drivers/regulator/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6363-vemc.o'
append_once drivers/pinctrl/mediatek/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += mt6886-eint.o'
append_once drivers/gpu/drm/tiny/Kconfig 'config ZIRCON_LKFB
	bool "MT6886 N16U bootloader framebuffer"
	depends on ARCH_MEDIATEK && OF_RESERVED_MEM && DRM_SIMPLEDRM=y'
append_once drivers/gpu/drm/tiny/Makefile 'obj-$(CONFIG_ZIRCON_LKFB) += zircon-lkfb.o'
append_once drivers/regulator/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6368-zircon.o'
append_once drivers/soc/mediatek/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += zircon_bootlog.o'
export KCONFIG_CONFIG="$out/.config"
bash scripts/kconfig/merge_config.sh -m -O "$out" arch/arm64/configs/gki_defconfig "$port/zircon.config"
kmake() { make -j"${JOBS:-7}" O="$out" "$@"; }
kmake olddefconfig
for opt in ARCH_MEDIATEK ARM64_4K_PAGES PINCTRL_MT6886 COMMON_CLK_MT6886 SERIAL_8250_MT6577 SCSI_UFS_MEDIATEK MT6886_UFS_HANDOFF RESET_TI_SYSCON ANDROID_BINDER_IPC RD_LZ4 SPI_MT65XX TOUCHSCREEN_GOODIX_BERLIN_SPI DRM_SIMPLEDRM ZIRCON_LKFB FB_DEVICE; do
    grep -qx "CONFIG_$opt=y" "$out/.config" || { echo "Missing $opt" >&2; exit 1; }
done
kmake Image modules
kmake INSTALL_MOD_PATH="$out/stage" INSTALL_MOD_STRIP=1 modules_install
"${PROBE_CC:-${CROSS_COMPILE:-}gcc}" -static -Os -Wall -Wextra -Werror -o "$out/probe" "$port/tools/probe.c"
cp "$out/arch/arm64/boot/Image" "$out/Image"
lz4 -l -12 -f "$out/Image" "$out/Image.lz4"
