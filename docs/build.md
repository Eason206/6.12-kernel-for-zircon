# 给 zircon 编译 6.12

[返回项目首页](../README.md)

## 只想跑一下 R2

[预发布包](https://github.com/Eason206/6.12-kernel-for-zircon/releases/tag/v0.2.0-lab)解压后，在解压目录执行 `bash run.sh`。需要 Python 3.9+、qemu-system-aarch64、dtc、fdtoverlay 和 fdtput。无须手机，也不需要固件。测试不会连 ADB 或 Fastboot。

**不要刷机。** 这是为 QEMU 准备的测试环境，无法启动手机上的 Android。不要把压缩包交给刷机工具，也不要用其中的内核替换 boot。

## 准备环境

仓库仅保存设备移植改动和工具。请在 Linux ARM64 的大小写敏感文件系统上使用独立的源码副本。准备 curl、tar、GCC、静态 libc、binutils、GNU make、bash、patch、bison、flex、bc、perl、openssl 及开发头、libelf 开发头、kmod、xz、lz4、rsync、Python 3.9 或更高版本。

下面的命令从仓库根目录执行。首次构建会下载固定版本的 Android Common Kernel。构建脚本会修改解压后的源码。

```bash
set -e
rev=105b5745f1d771060aa9fb7f75821f69bb2298fd
mkdir -p work/build
mkdir work/linux
curl -fL --retry 3 "https://codeload.github.com/aosp-mirror/kernel_common/tar.gz/$rev" -o work/ack.tar.gz
tar xzf work/ack.tar.gz --strip-components=1 -C work/linux
JOBS=7 bash tools/build.sh work/linux work/build
JOBS=7 bash tools/build-gpu.sh work/linux work/build
bash tools/build-tee.sh work/linux work/build
bash tools/build-test.sh work/linux work/build
python3 tools/qemu-test.py work/build/Image work/build/probe - work/build/test
```

内核输出为 `work/build/Image` 和 `work/build/Image.lz4`，生成的模块在 `work/build/stage/lib/modules`。内核变动后请重跑四条构建命令。每次更换配置或分支请使用空的源码及输出目录。

GPU 脚本下载 [NothingOSS 的 MT6886 模块源码](https://github.com/NothingOSS/android_kernel_modules_nothing_mt6886/tree/96b14197159f477fcabb7978c558b689586f9838/gpu/gpu_mali/mali_valhall/mali-r38p1)，校验 SHA-256 后仅使用 r38p1 子树。可以把这份 tar.gz 的路径作为第三个参数。使用通用 DT 后端和 MT6886 电源状态检查，没有移植完整 GPUEB、GED、DVFS 和受保护内存服务。内核内的 Panthor 模块不作为原机 Android 图形栈的替代品。

`patches/zircon-android16-6.12.patch` 是对固定内核快照的综合补丁，便于查看改动。构建脚本已经包含相同修改，无需再应用综合补丁。Kbase 是单独编译的外部模块。不要提交构建目录及其中的签名私钥。

## 用本地镜像验证

仓库未包含固件、测试镜像或编译产物。以下命令需要本地设备镜像、dtc、fdtget、fdtoverlay 和 qemu-system-aarch64。按实际情况调整 IMAGES。boot-lab.py 仅接受脚本中记录的四个启动镜像哈希，容器仅在内存中进行格式测试。

```sh
IMAGES="$HOME/Downloads/ZIRCON.OS4.0.3.0.XPTCNXM/images"
OUT=work/build
python3 tools/board.py "$IMAGES/vendor_boot.img" "$IMAGES/dtbo.img" "$OUT/target"
python3 tools/qemu-test.py "$OUT/Image" "$OUT/probe" "$OUT/target/zircon.dtb" "$OUT/test"
python3 tools/boot-lab.py "$IMAGES" "$OUT"
```

## 核对旧模块

复查全部旧模块还需 fsck.erofs 和 shasum。沿用上一节的 IMAGES 和 OUT。以下扇区范围仅适用于这份 raw super 的 vendor_dlkm_a，先校验提取结果。

```sh
mkdir -p work
dd if="$IMAGES/super.img" of=work/vendor_dlkm.img bs=4096 skip=1862144 count=6698
echo '8d747cbb840f8a32a322ef8c72352dc11b1855389e1daba955374fa4133a7d5c  work/vendor_dlkm.img' | shasum -a 256 -c - &&
fsck.erofs --extract=work/dlkm work/vendor_dlkm.img &&
python3 tools/module-audit.py "$IMAGES/vendor_boot.img" "$OUT/Module.symvers" "$OUT/target" --dlkm work/dlkm/lib/modules &&
python3 tools/verify.py "$OUT"
```

## 怎么看结果

[测试脚本](../tools/qemu-test.py)在 QEMU virt 上用保留内存模拟部分寄存器。四个日志均写入 `$OUT/test/`。

| 日志 | 预期结果 |
| --- | --- |
| `power-off.log` | 出现 `UFS power or bus handoff incomplete`，驱动拒绝接管。这里报错才算通过 |
| `power-on.log` | 出现 `BOUND mt6886-ufs-handoff` 和 `UFS_PD on`，表示模拟的电源状态通过了检查 |
| `power-bad-fb.log` | 故意缩小内存保留区，驱动必须拒绝接管，不能有 `FB_TEST` 成功记录 |
| `ramdisks.log` | `RAMDISKS` 一行列出 Skyward、init 和 modules.load 的字节数。测试进程加载新编译的 zsmalloc 和 zram 后打印 `INIT_DONE` |

[verify.py](../tools/verify.py) 固定检查这次实验的版本号、模块数量和日志标记。更换内核配置或固件后，先核对变化的原因，再决定是否更新测试预期。

## R2 的结果该怎么读

- `FB_TEST` 在 QEMU 映射的 SimpleDRM 帧缓冲中写入再读回末端像素。实际屏幕需由 LK 先点亮，传入与保留内存匹配的 `atag,videolfb`。1220×2712、4992 字节行距和 ARGB8888 仍待实测。这里没有完整的 DSI、DSC、背光、刷新率切换或休眠恢复。
- `N16U_TEST` 用测试模块编译同一份 Goodix 解析代码，在虚拟输入设备上验证 19520×43392 坐标、双指、松手与校验。未验证实物 SPI、中断和电源时序。PMIF 增加了仅面向 MT6368 VIBR 的读写，不能据此推断触控供电已在手机验证。
- `LOADED /test-mali_kbase.ko` 表明内核加载了模块。模拟的 GPU 供电未就绪，预期日志包含 `MFG power not ready`。没有 GPU 硬件、固件或渲染测试。即使 UK 版本相同也不代表原机用户态驱动已经兼容。
- `ramdisks.log` 需要本地原始镜像，测试包不会分发这些镜像。虚拟机的测试进程不启动 Android init 或 Skyward。

### MT6886 实验增量

本次启用 tee、optee 和单独的 zircon_tee 模块。小米公开驱动使用 SMC 且不依赖标准 OP-TEE 节点。适配模块仅在 MT6886、PSCI SMC 且没有现存 OP-TEE 节点时尝试注册，保留上游固件身份与能力检查。它不能提供 MiTEE 固件，不能证明 KeyMint 可用。QEMU 不具备该硬件，不能把 zircon_tee 放进虚拟机必选模块清单。测试会单独检查其拒绝行为。

Kbase 对每个 MFG 域等待最多 20 毫秒，电源或总线未准备好时延后探测，未新增未验证的电源寄存器写入。尚缺完整 GPUEB 上电流程。仅供离线开发，禁止刷机。

### 检查首阶段内置配置和虚拟中断

参考 [SetsuNeko 的 daumier 移植记录](https://github.com/SetsuNeko/android_kernel_xiaomi_mt6983-android18-7.3/blob/a8d39805cfcc4bdb3ae00cb782b701a0c0b374e61fa489016efe5b0f9c6cb8c5/docs/daumier_7.3_builtin_port_log.md) 中的虚拟 EINT 排查方法。在 board.py 合并原机 DTB 和 DTBO 后执行：

```sh
python3 tools/check-early.py work/build/Image work/build/target/zircon.dtb
```

daumier 的 SPMI RCS 用 EINT 243，zircon 的编号范围是 0–242。实际 RCS 走 215（bank 4，bit 16），超出 203 个普通 GPIO 的范围。Goodix 走 96（bank 1，bit 11）。脚本核对中断父节点、路由和 Image 内嵌配置。通过只说明静态接线和配置符合预期。当前 PMIF 只做轮询读写，尚未实现 RCS 子中断分发。

GPU 方面，daumier 使用 G710 和 r32p1。zircon 保留匹配原厂用户态的 G610 r38p1。后续要接 GPUEB 通信、GPUFreq 供电回调和 GED，不能把等待电源状态当成主动上电。参考项目使用的 Microtrust 和 Trustonic 栈也不能代替本机 MiTEE。
