# 6.12 kernel for zircon

Redmi Note 13 Pro+（zircon，MT6886）的 Android 6.12 内核移植。当前版本为 `6.12.52-zircon-bringup`，使用 ARM64 与 4 KiB 页面。

**实验阶段，请勿刷入手机。** 目前只在 QEMU virt 启动到测试用 PID 1，尚未验证真机启动和 Android 系统。

| 路径 | 内容 |
|---|---|
| [kernel](kernel/) | MT6886 时钟、GPIO、外部中断、UFS 电源域、PMIF 和 VEMC 驱动 |
| [zircon.config](zircon.config) | 在 `gki_defconfig` 上合并的配置增量 |
| [tools/build.sh](tools/build.sh) | 为独立的 Android Common Kernel 源码副本应用改动并编译 |
| [完整补丁](patches/zircon-android16-6.12.patch) | 用于手动移植或审查。运行构建脚本时无需提前应用 |
| [tools](tools/) | 设备树解析、模块兼容性审计和 QEMU 验证 |

## 验证范围

- 在 ARM64 Linux 上使用 GCC 14.2、binutils 2.44 编译了内核与 103 个模块。该实验配置未经过 GKI 认证。
- 在 QEMU 中以保留内存模拟部分寄存器，检查了时钟读数、GPIO 绑定、147 条 EINT 映射，以及 UFS 电源未就绪和已就绪两种情况。没有验证物理中断和 UFS 读写。
- 测试进程验证了 Skyward 与 Android 启动文件解包，加载了本次构建的 `zsmalloc` 和 `zram`，并观察到 `zram0`。未运行原机 Android 服务。
- 对照 OS4.0.3.0.XPTCNXM 样本，vendor_boot 与 vendor_dlkm 共 439 个旧模块文件，按内容去重后为 412 个。全部存在 `module_layout` CRC 差异，无法直接复用。参见 [Android KMI 说明](https://source.android.com/docs/core/architecture/kernel/stable-kmi)。

## 代码来源

锁定 [Android Common Kernel 镜像 105b5745](https://github.com/aosp-mirror/kernel_common/commit/105b5745f1d771060aa9fb7f75821f69bb2298fd) 的 android16-6.12 源码快照。仓库归档内的提交号与 Makefile 为依据，当前分支头可能已经更新。驱动表、寄存器定义和移植参考来自 [MiCode zircon-t-oss 7fa406d0](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17)，主要涉及 drivers/clk/mediatek、drivers/pinctrl/mediatek、drivers/soc/mediatek、drivers/spmi、drivers/regulator 和 include/dt-bindings。保留原始版权声明和 GPL 许可。

## 构建

仓库仅保存设备移植改动和工具。请在 Linux ARM64 的大小写敏感文件系统上使用独立的源码副本。准备 curl、tar、GCC、静态 libc、binutils、GNU make、bash、patch、bison、flex、bc、perl、openssl 及开发头、libelf 开发头、kmod、xz、lz4、rsync、Python 3.9 或更高版本。

在仓库根目录执行以下命令。构建脚本会修改解压后的源码。

```bash
set -e
rev=105b5745f1d771060aa9fb7f75821f69bb2298fd
mkdir -p work/build
mkdir work/linux
curl -fL --retry 3 "https://codeload.github.com/aosp-mirror/kernel_common/tar.gz/$rev" -o work/ack.tar.gz
tar xzf work/ack.tar.gz --strip-components=1 -C work/linux
JOBS=7 bash tools/build.sh work/linux work/build
```

内核输出为 `work/build/Image` 和 `work/build/Image.lz4`，生成的模块在 `work/build/stage/lib/modules`。后续重新构建只需重复最后一行。不要提交构建目录及其中的签名私钥。

## 可选的本地验证

仓库未包含固件、测试镜像或编译产物。以下命令需要本地设备镜像、dtc、fdtget、fdtoverlay 和 qemu-system-aarch64。按实际情况调整 IMAGES。boot-lab.py 仅接受脚本中记录的四个启动镜像哈希，生成的未签名容器只供离线测试。

```sh
IMAGES="$HOME/Downloads/ZIRCON.OS4.0.3.0.XPTCNXM/images"
OUT=work/build
python3 tools/board.py "$IMAGES/vendor_boot.img" "$IMAGES/dtbo.img" "$OUT/target"
python3 tools/qemu-test.py "$OUT/Image" "$OUT/probe" "$OUT/target/zircon.dtb" "$OUT/test"
python3 tools/boot-lab.py "$IMAGES" "$OUT"
```

复查全部旧模块还需 fsck.erofs。以下扇区范围仅适用于这份 raw super 的 vendor_dlkm_a，先校验提取结果。

```sh
mkdir -p work
dd if="$IMAGES/super.img" of=work/vendor_dlkm.img bs=4096 skip=1862144 count=6698
echo '8d747cbb840f8a32a322ef8c72352dc11b1855389e1daba955374fa4133a7d5c  work/vendor_dlkm.img' | shasum -a 256 -c - &&
fsck.erofs --extract=work/dlkm work/vendor_dlkm.img &&
python3 tools/module-audit.py "$IMAGES/vendor_boot.img" "$OUT/Module.symvers" "$OUT/target" --dlkm work/dlkm/lib/modules &&
python3 tools/verify.py "$OUT"
```

## 真机阶段

第一步是准备可恢复的独立实验环境和早期串口日志，确认引导器交付的 FDT、内存保留区、GIC 和 CPU 启动。然后验证 PMIF 读取、VEMC、总线保护、UFS 链路和分区只读枚举。待存储可用后，重建首阶段模块清单和 ramdisk，再接 MT6886 显示链、N16U 面板、Goodix 9916R、Mali、USB、充电、热控、基带和无线驱动。没有这些验证前，不适合作为日用内核。
