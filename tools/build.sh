#!/usr/bin/env bash
set -euo pipefail
port=$(cd "$(dirname "$0")/.." && pwd)
src=$(cd "${1:?supply an extracted android18-7.3 source tree}" && pwd)
out=$(mkdir -p "${2:-$port/out/build}" && cd "${2:-$port/out/build}" && pwd)
export ARCH=arm64 KBUILD_BUILD_USER=zircon KBUILD_BUILD_HOST=builder
cd "$src"
test "$(make -s kernelversion | cut -d. -f1,2)" = 7.3
test -f arch/arm64/configs/gki_defconfig
if ! patch --dry-run --silent -R -f -p1 < "$port/patches/banked-eint.patch" >/dev/null; then
    patch --forward -p1 < "$port/patches/banked-eint.patch"
fi
if ! patch --dry-run --silent -R -f -p1 < "$port/patches/n16u-touch.patch" >/dev/null; then
    patch --forward -p1 < "$port/patches/n16u-touch.patch"
fi
if ! patch --dry-run --silent -R -f -p1 < "$port/patches/mitee73.patch" >/dev/null; then
    patch --forward -p1 < "$port/patches/mitee73.patch"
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
	select REGMAP_SPMI
	select MFD_SYSCON'
append_once drivers/pmdomain/mediatek/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6886-ufs.o'
append_once drivers/spmi/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6886-pmif.o'
append_once drivers/regulator/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6363-vemc.o'
append_once drivers/pinctrl/mediatek/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += mt6886-eint.o'
append_once drivers/gpu/drm/sysfb/Kconfig 'config ZIRCON_LKFB
	bool "MT6886 N16U bootloader framebuffer"
	depends on ARCH_MEDIATEK && OF_RESERVED_MEM && DRM_SIMPLEDRM=y'
append_once drivers/gpu/drm/sysfb/Makefile 'obj-$(CONFIG_ZIRCON_LKFB) += zircon-lkfb.o'
append_once drivers/regulator/Makefile 'obj-$(CONFIG_MT6886_UFS_HANDOFF) += mt6368-zircon.o'
append_once drivers/soc/mediatek/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += zircon_bootlog.o'
append_once drivers/tee/Makefile 'obj-$(CONFIG_PINCTRL_MT6886) += zircon_tee.o'
export KCONFIG_ALLCONFIG="$port/zircon73.config"
make O="$out" allnoconfig
make -k -j"${JOBS:-7}" O="$out" Image
for key in ARCH_MEDIATEK PINCTRL_MT6886 COMMON_CLK_MT6886 MT6886_UFS_HANDOFF SCSI_UFS_MEDIATEK SPI_MT65XX TOUCHSCREEN_GOODIX_BERLIN_SPI DRM_SIMPLEDRM ZIRCON_LKFB PSTORE_RAM PSTORE_CONSOLE UNIX98_PTYS SECURITY_SELINUX ANDROID_BINDER_IPC VIRTIO_BLK DM_VERITY EROFS_FS SYSCTL BLK_CGROUP CPUSETS_V1 MEMCG TEE OPTEE SCSI_UFSHCD_PCI SCSI_UFS_BSG BLK_DEV_BSG; do
    grep -qx "CONFIG_$key=y" "$out/.config" || { echo "Missing $key" >&2; exit 1; }
done
cp "$out/arch/arm64/boot/Image" "$out/Image"
lz4 -l -12 -f "$out/Image" "$out/Image.lz4"
