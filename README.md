# 6.12 for zircon

想把 Redmi Note 13 Pro+（MT6886）从 5.15 拉到 6.12，先把改过的东西放这。

**目前只在 QEMU 里跑过，没上机，别刷。**

底子用的 [android16-6.12](https://github.com/aosp-mirror/kernel_common/commit/105b5745f1d771060aa9fb7f75821f69bb2298fd)，驱动从小米放出来的 [zircon-t-oss](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17) 往 6.12 搬。仓库里只放了改动，想自己编的看[这里](docs/build.md)。

## 进度

`Image.lz4` 编出来了。拿带 Skyward 的那版 `OS4.0.3.0.XPTCNXM` 跑了下，两个 ramdisk 都能解开。现在用[自己写的 init](tools/probe.c) 测，能加载新编的 zsmalloc 和 zram。Android 还没跑。

这版 ROM 有个容易搞混的地方，系统是 17T 的，底下跑的还是 zircon 的 5.15.194。把 `vendor_boot` 和 `vendor_dlkm` 里的 ko 去重后挨个[对了下](tools/module-audit.py)，412 个，没一个能直接给这版 6.12 用。

现在主要在弄 UFS。翻设备树的时候发现，6886 这颗 UFS 主控挂的居然是 `mediatek,mt8183-ufshci`，6.12 里现成的驱动就能匹配上。麻烦在供电这边。

目前[这段代码](kernel/drivers/pmdomain/mediatek/mt6886-ufs.c)只接手 bootloader 已经上好电的情况。QEMU 里能改寄存器的模拟值，两种情况都好测。真机上 LK 跳进内核那一刻，UFS 和 PHY 到底是什么状态，还缺一份早期串口日志。

有 zircon 的开机串口 log 的话，麻烦[丢一份](https://github.com/Eason206/6.12-kernel-for-zircon/issues)。最想看 LK 最后几行到内核开始探测 UFS 这段。记得把串号打码。
