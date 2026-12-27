# 给 zircon 编译 6.12

[返回项目首页](../README.md)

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
```

内核输出为 `work/build/Image` 和 `work/build/Image.lz4`，生成的模块在 `work/build/stage/lib/modules`。后续重新构建只需重复最后一行。不要提交构建目录及其中的签名私钥。

## 用本地镜像验证

仓库未包含固件、测试镜像或编译产物。以下命令需要本地设备镜像、dtc、fdtget、fdtoverlay 和 qemu-system-aarch64。按实际情况调整 IMAGES。boot-lab.py 仅接受脚本中记录的四个启动镜像哈希，生成的未签名容器只供离线测试。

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

[测试脚本](../tools/qemu-test.py)在 QEMU virt 上用保留内存模拟部分寄存器。三个日志均写入 `$OUT/test/`。

| 日志 | 预期结果 |
| --- | --- |
| `power-off.log` | 出现 `UFS power or bus handoff incomplete`，驱动拒绝接管。这里报错才算通过 |
| `power-on.log` | 出现 `BOUND mt6886-ufs-handoff` 和 `UFS_PD on`，表示模拟的电源状态通过了检查 |
| `ramdisks.log` | `RAMDISKS` 一行列出 Skyward、init 和 modules.load 的字节数。测试进程加载新编译的 zsmalloc 和 zram 后打印 `INIT_DONE` |

[verify.py](../tools/verify.py) 固定检查这次实验的版本号、模块数量和日志标记。更换内核配置或固件后，先核对变化的原因，再决定是否更新测试预期。
