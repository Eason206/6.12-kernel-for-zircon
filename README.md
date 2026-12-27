# Linux 6.12 for zircon

给 **Redmi Note 13 Pro+（MT6886）** 换个内核，从 5.15 一口气跳到 6.12。

> **开机了吗？**<br>
> 开了，QEMU 开了。手机本人还没上场。

目前跑到了自己写的 [PID 1](tools/probe.c)。它能加载两个新编的模块，找到 `zram0`，然后很有礼貌地关机。

**真机没测，Android 桌面也没见到。仓库里没有刷机包，先别拿主力机试。**

[编译与测试](docs/build.md) · [驱动源码](kernel/drivers/) · [完整补丁](patches/zircon-android16-6.12.patch) · [配置](zircon.config)

## 直接换个 Image 能行吗？

拆开手头这套 `OS4.0.3.0.XPTCNXM` 看了一眼，光 `vendor_boot` 里就有 206 个内核模块，`vendor_dlkm` 里还有 233 个。

按文件内容去重，剩下 412 个。拿它们跟这次编出来的 6.12 逐个对，**这 412 个模块的 `module_layout` 校验值全都对不上**。一个幸存者都没有。

所以这个仓库里占大头的是联发科的驱动。想自己对一遍，可以跑 [module-audit.py](tools/module-audit.py)，它会把每个模块缺哪些符号、哪些 CRC 不一致都列出来。

## 现在跑到哪了

从 QEMU 串口里摘了几行，进度以这个为准。

```text
INIT 6.12.52-zircon-bringup aarch64 page=4096
BOUND mt6886-ufs-handoff 70022000.power-controller
LOADED /test-zsmalloc.ko
LOADED /test-zram.ko
ZRAM_BYTES 0
INIT_DONE
```

- **编译**　ARM64 内核和 103 个模块编过了。上面实际加载过的是 `zsmalloc` 和 `zram`。
- **GPIO 和中断**　接了 203 个 GPIO，从设备树读出了 5 组、147 条外部中断映射。真机的中断信号能不能送到驱动，还得接上硬件看。
- **时钟和 UFS**　用内存模拟寄存器，测了时钟读数和电源接管。上面那行 `BOUND` 只说明电源状态检查通过。离读出手机里的分区还有一段路。
- **启动文件**　能解开这套包的两个 ramdisk，找得到 Skyward 和 Android 的 `init`。它俩都没跑，干活的是开头那个测试进程。

## 下一关，先让手机说句话

最想看到的，是从 **zircon 真机串口** 打出来的第一行 `Linux version 6.12`。

拿到早期日志之后，先看 CPU 和中断控制器，再顺着 PMIF、VEMC 查到 UFS。等能只读列出分区了，再接首阶段模块、N16U 屏幕、Goodix 9916R 触控和 Mali GPU。

如果你也在折腾 MT6886，手上有早期串口或 UFS 初始化记录，欢迎来 [Issues](https://github.com/Eason206/6.12-kernel-for-zircon/issues) 一起看日志。带上机型、底包版本和出错前后几十行日志就很有用。发之前记得抹掉序列号、IMEI 和 MAC 地址。

## 代码从哪来

内核底子是 [Android Common Kernel · android16-6.12](https://github.com/aosp-mirror/kernel_common/commit/105b5745f1d771060aa9fb7f75821f69bb2298fd)，MT6886 的驱动表和寄存器定义参考了小米公开的 [MiCode · zircon-t-oss](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17)。

这是个人移植项目，使用 GCC 14.2 和 binutils 2.44 构建，未做 GKI 认证。[GPL-2.0](LICENSE)
