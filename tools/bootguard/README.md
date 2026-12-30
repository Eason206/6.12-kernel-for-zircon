# MT4.1 · zircon 6.12 启动日志与回退实验

仅用于电脑上的 QEMU。不提供手机刷机包，也不会连接 ADB 或 Fastboot。内置日志驱动从 core_initcall 开始记录，不能捕获更早的异常。独立的 zircon_bootlog.ko 只为之前的 MT3 测试内核编译，不能装在原厂 5.15 或已经内置该驱动的内核中。

在解压目录运行以下命令，需 Python 3、qemu-system-aarch64 、dtc、fdtoverlay、fdtget 和 fdtput。Apple Silicon 默认 HVF，其他机器默认 TCG。

```sh
python3 trial.py . normal
python3 trial.py . panic
python3 trial.py . timeout
```

每次启动记录在 logs 下独立目录。normal 要求启动到测试 PID 1 并正常关机。panic 仅对虚拟机省去 initramfs，触发挂载根文件系统失败，保存串口、ramoops.bin 和 console-ramoops.txt。timeout 用 QEMU 暂停虚拟 CPU，模拟无任何输出的卡死。此时可能没有内核日志。

电脑上的脚本为本次试启动设置一次机会。失败后校验并重新启动 MT3 虚拟机，结果见 state.json 和 fallback.log。脚本退出或电脑断电后没有后台守护程序。该测试没有模拟小米 LK 或验证手机跨重启内存保留。虚拟机专用的内存地址不能移植到手机。

采用 [daumier 的内置驱动思路](https://github.com/SetsuNeko/android_kernel_xiaomi_mt6983-android18-7.3/tree/Antigravity)。tools/build.sh 将记录器与 MT6886 pinctrl 一同链接，沿用原有的 6.12.52 基线。要为未内置记录器的 MT3 构建独立模块，可用 bash tools/bootguard/module.sh 内核源码目录 内核构建目录。需要对应的构建签名密钥。

真机前提仍缺：运行时保留内存布局、可启动且已确认成功的备用槽、引导器的重试计数与看门狗行为、可独立恢复的通道。原厂包中的 system_b、vendor_b 为空不能证明当前手机存在可用备用系统。内核不改 misc、槽位或任何启动分区。

## MT4.1

只适用于 Redmi Note 13 Pro+（zircon / MT6886）的固定 QEMU 测试包。每次先核对两份内核、测试 ramdisk、设备树与模拟配置的 SHA-256，再实际启动 MT3 验证备用环境。失败则不启动候选内核。并发任务会被拒绝。若候选启动时脚本中断，保留 .restore-pending 文件。下一次在同一目录运行任一场景时只启动备用内核。没有常驻程序，需手动重新启动脚本。不要删除该标记或在测试时换目录。

运行 `python3 test_guard.py .` 可验证输入损坏、并发与模拟中断恢复。启动记录器为 MT4 的原版，MT4.1 更新的是电脑上的测试控制程序。SHA-256 用于校验指定测试文件，不能替代真实设备的可信启动。
