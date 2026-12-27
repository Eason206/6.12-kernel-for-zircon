# 6.12 for zircon

给 Redmi Note 13 Pro+（MT6886）移植 6.12

能编，没上机，别刷。QEMU 里用的是[这个小程序](tools/probe.c)当 init，能加载 zram，Android 还没跑。

先搞 UFS，能读到分区了再管亮屏。

目前有个地方没搞清楚，**zircon 的 LK 跳内核之前会不会把 UFS 下电？** [我这边的写法](kernel/drivers/pmdomain/mediatek/mt6886-ufs.c)依赖 LK 把电留着，关了就得自己补上电时序。谁手里有原厂开机的串口 log，求一份 LK 末尾那段，打码后丢 [issue](https://github.com/Eason206/6.12-kernel-for-zircon/issues) 就行。

[编译](docs/build.md) / [6.12 源码](https://github.com/aosp-mirror/kernel_common/commit/105b5745f1d771060aa9fb7f75821f69bb2298fd) / [小米开源的 5.15](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17)
