# zircon 启动对照实验

仅在 QEMU virt 上运行。8 个虚拟 CPU、2 GiB RAM、GICv3、4 KiB 页面。使用 Redmi Note 13 Pro+ 原厂 OS3.0.305.0.WNOCNXM boot v4 中未改动的 5.15.194 内核。虚拟 B 槽试启动 6.12.52，内置 zircon_bootlog。测试用的是独立静态 PID 1。

run.py 仅接受实验时锁定哈希的镜像。A/B 是新目录里的普通文件，脚本写入 B 后回读校验并解包，QEMU 直接启动解包出的 Image。没有复刻 LK、物理分区或硬件 AVB，不能据此判断真机会回退。A 测试环境通过后才允许 B 试一次。升级成功标志只针对测试 PID 1。每个场景独立，发生失败会在同次运行中重启 A。进程被杀死时无后台守护。

android.py 另外使用未改动的原厂 vendor_boot 与 init_boot，对比两颗内核在没有虚拟系统盘时的失败位置。SLOTLAB_EL2=1 使用 QEMU 的 SMC 路径，SLOTLAB_WDT=1 在虚拟机预留 RAM 中增加看门狗和定时器寄存器窗口，未模拟计时、中断和真实复位。禁止将测试设备树移植到手机。

依赖 QEMU 11.1、dtc、fdtput、fdtoverlay、lz4、Python 3.9 以上。需自备对应原厂文件和本机实验签名的 B 镜像。脚本不会读取手机。

    aarch64-linux-gnu-gcc -static -Os -s init.c -o init
    python3 run.py "$IMAGES/boot.img" "$BOOT_B" init runs
    python3 android.py "$IMAGES" "$BOOT_B" init android
    SLOTLAB_EL2=1 SLOTLAB_WDT=1 python3 android.py "$IMAGES" "$BOOT_B" init wdt --slot a

仅 QEMU 使用 0x71000000 的 1 MiB 虚拟保留区。检测到 panic 后，通过 QEMU monitor 保存该区域并注入下一次 5.15 启动。PID 1 只读挂载 pstore 并逐条输出。pstore-*.txt 来自第二次启动读到的记录。无输出停机和未配置保留区时只能依靠超时或串口。

详见 [基线结果](baseline.json)。当原厂 aee_hangdet 调用 SMC 时，HVC 配置下出现未定义指令。换用 SMC 后，出现读 0x24 的空指针。参考 MiCode hangdet.c 中 WDT_NONRST_REG2 和 of_iomap 的用法补入两个窗口，aee_hangdet 随后加载通过，停在 log_store 的无效 SRAM 头。原厂模块与 6.12 混用时 bootprof.ko 装载失败。上述故障属于模拟环境，不能用于认定此前真机卡 Logo 的根因。
