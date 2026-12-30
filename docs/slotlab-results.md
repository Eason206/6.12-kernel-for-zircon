# zircon · QEMU 回归记录

每行是独立的虚拟槽位实验。A 为原厂 5.15.194，B 为 7.3.2。两者运行同一个静态 PID 1。带启动故障的场景需要 A 再次启动成功。写入中断和镜像损坏应当在执行 B 前被拒绝。没有模拟器以外的恢复保证。

## 第二轮

Image SHA-256 `7fb80d7aef16074accc54ad7d089babe76cfffe3c7ee983c4abd6f3585d46cf0`

| 场景 | 加速器 | B 槽结果 | 回到 A | pstore 文件数 |
|---|---|---|---|---|
| bad-fb | tcg | ok | ok | 0 |
| bus-blocked | tcg | ok | ok | 0 |
| corrupt | tcg | rejected | ok | 0 |
| duplicate-eint | tcg | ok | ok | 0 |
| early-stop | tcg | timeout | ok | 0 |
| hang | tcg | timeout | ok | 1 |
| init-exit | tcg | panic | ok | 2 |
| no-root | tcg | panic | ok | 2 |
| no-store | tcg | panic | ok | 0 |
| partial | tcg | rejected | ok | 0 |
| ufs-ready | tcg | ok | ok | 0 |
| upgrade | tcg | ok | — | 0 |

## 第三轮

Image SHA-256 `1477fd2f85b70cc178385f35cf88b35e8334e23bec1beeb35607e768e4f32d88`

| 场景 | 加速器 | B 槽结果 | 回到 A | pstore 文件数 |
|---|---|---|---|---|
| bad-fb | hvf | ok | ok | 0 |
| bus-blocked | hvf | ok | ok | 0 |
| corrupt | hvf | rejected | ok | 0 |
| duplicate-eint | hvf | ok | ok | 0 |
| early-stop | hvf | timeout | ok | 0 |
| hang | hvf | timeout | ok | 1 |
| init-exit | hvf | panic | ok | 2 |
| no-root | hvf | panic | ok | 2 |
| no-store | hvf | panic | ok | 0 |
| partial | hvf | rejected | ok | 0 |
| ufs-ready | hvf | ok | ok | 0 |
| upgrade | hvf | ok | — | 0 |

## Android 用户空间

第一轮原厂 init 在 devpts 和 selinuxfs 挂载处退出。第二轮在 QEMU 快照系统盘上创建了 9 张 dm-verity 表，进入第二阶段 init。随后在 SetKptrRestrict 主动重启。原厂 5.15 读回的 console-ramoops-0 中包含以下片段。

```text
[   20.974582] init: Cannot open for reading: /proc/sys/kernel/kptr_restrict
[   20.986927] init: Unable to set adequate kptr_restrict value!
[   21.020368] init: InitFatalReboot: signal 6
[   22.051674] zircon_bootlog event=reboot phase=7 uptime_ms=20575
```

第三轮启用 SYSCTL、BLK_CGROUP、CPUSETS_V1 和 MEMCG，已越过上述失败点。首测发现 apexd-bootstrap 打开 5 个 loop 设备时返回 EBUSY。仅在 QEMU 写时复制快照的启动参数中测试 Linux 默认的 bdev_allow_write_mounted=1 行为，5 个软件包随后全部激活。该选项放宽挂载中块设备的写限制，不建议带到手机上，未写入设备内核配置。dm-verity 保持 enforcing。

最终虚拟系统盘为 Android 16 OS3.0.305.0.WNOCNXM 用户空间。7.3 使用内置驱动，不加载原机 5.15 模块。完成 9 张 verity 表、init 第二阶段、32 位厂商自检和 5 个 APEX 的挂载。启动 vold 进程后未确认服务完全就绪。MiTEE 缺少对应的安全世界，KeyMint 初始化失败，测试程序在捕获此错误后主动停止虚拟机。5.15 回读了 console-ramoops-0，包含以下错误。

```text
[   66.496153] [MITEE]TEEC_InitializeContext failed with code 0xffff0008
[   66.496398] [MITEE]Failed to init to mitee keymint:-65528
```

这里没有 Android 桌面或物理设备的成功记录。模拟器使用的 VirtIO 控制器、QEMU CPU 和模拟寄存器不能取代联发科硬件测试。
