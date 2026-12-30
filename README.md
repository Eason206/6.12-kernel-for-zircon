# Linux 7.3 for zircon

Redmi Note 13 Pro+ / MT6886

这个分支从原厂 5.15.194 开始测，虚拟 B 槽换成了 `7.3.2-zircon-early`。之前的 6.12 留在 [main](https://github.com/Eason206/6.12-kernel-for-zircon/tree/main)。

**只在 QEMU 里测过，别刷。** 测试里的 A 和 B 是电脑上的两个文件。5.15 回读到 panic 的前提是测试脚本先把模拟器保留内存存下来，下一次启动再交回去。手机的 LK 会不会保留这块内存，目前不知道。

7.3 已在虚拟机跑到 Android 16 的第二阶段 init，5 个启动 APEX 都挂上了。最后卡在 MiTEE KeyMint，没进桌面。[测试记录和 pstore 摘要](docs/slotlab-results.md)

## 哪一步出过问题

拿原厂 5.15 配原厂 ramdisk，开到 `aee_hangdet` 就挂了。pstore 里第一次看到的是 `kwdt_thread → __arm_smccc_smc`，换成带 EL2 的虚拟机后，变成 `readl` 读了 0x24。

对着 [小米的 hangdet.c](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/blob/7fa406d0629b399747a34967851e429738a4ca17/drivers/misc/mediatek/aee/hangdet/hangdet.c) 看，0x24 正好是 WDT_NONRST_REG2 的偏移。给虚拟设备树补上 watchdog 和 systimer 两段寄存器窗口，这次模块加载过去了。再往下是 `log_store` 读到空的 SRAM 头。模拟器没跑过小米 LK，这里留着原始报错。

## 代码

- [编译和复测](docs/7.3.md) · [虚拟槽位测试](tools/slotlab/) · [板级配置](zircon73.config)
- [Android Common Kernel 7.3.2](https://android.googlesource.com/kernel/common/+/af63e347589d2845d9db5a2775388cdc966b2a12/) · [MiCode zircon-t-oss](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17)

参考了 [xaga 的启动记录器](https://github.com/xaga-android18-7-3-devs/android_kernel_xiaomi_mt6895-android18-7.3/blob/63b577e30d139af058ecd0d0ab52e84712a56df7/drivers/misc/xaga-marker-writer.c) 和 [daumier 的内置驱动方案](https://github.com/SetsuNeko/android_kernel_xiaomi_mt6983-android18-7.3/blob/a8d39805cfcc4bdb3ae00cb782b701a0c0b374e61fa489016efe5b0f9c6cb8c5/docs/daumier_7.3_builtin_port_log.md)。保留 zircon 的 203 个 GPIO、147 条 EINT 映射、N16U 和 Goodix 配置。xaga 的 log_store 地址没往这台上套。
