# zircon diag1 · 仅限离线验证，未经真机验证

目标是区分内核是否已进入用户态、LK 帧缓冲是否可用、触摸事件是否到达。这个实验镜像无法启动 Android，不能用作日常内核或救砖包。**请勿刷写。** 没有在真机确认引导器是否接受镜像、能否进 Fastboot、能否恢复或关机。即使能进诊断界面也无法自动恢复原系统。

与 R2 的区别

- 直接链接静态的 `/init`。设置 `CONFIG_INITRAMFS_FORCE=y`，忽略引导器额外传入的 ramdisk，因而也不会启动 Android、Skyward 或原厂恢复环境。
- 不启用 MTK UFS 主控，不挂载用户分区，不加载外部模块。测试程序没有 shell、网络或刷写功能。内核仍会初始化硬件，包括 GPIO、时钟和触控供电。并非对硬件完全没有影响。
- 尝试接管 N16U 已点亮的帧缓冲，强制提交显示模式后显示 RGB 色条。程序监听 `goodix_ts` 并绘制触点。若看不到画面，无法仅凭 Logo 判断卡在哪一步。
- 进入 PID 1 后约 60 秒请求关机。QEMU 默认的 linux,dummy-virt 机型缩短为约 3 秒。若未进入 PID 1、内核卡死或固件不支持关机，此机制无法保证生效。不会自动重新刷写或切换槽位。
- 不包含 Mali 图形加速、完整 DSI 面板驱动或 Android 服务。实际触控、屏幕和电源均未在手机上验证。

## 本地复现

使用独立目录，按 [R2 文档](../../docs/build.md) 准备 Linux ARM64 环境并运行 `tools/build.sh`。以下步骤会更改该构建目录的内核配置。不要复用交付 R2 的输出目录。IMAGES 指向本地 OS4.0.3.0.XPTCNXM 样本，四个原始文件的 SHA-256 必须与 [boot-lab.py](../boot-lab.py) 一致。

```sh
bash tools/diag/build.sh work/linux work/build
python3 tools/diag/package.py "$IMAGES" work/build
```

脚本从本地模板生成未签名 v4 容器，验证解压后的 ARM64 Image 和内嵌 init，再通过 QEMU 测试独立启动、带外部 ramdisk 启动及无帧缓冲启动。QEMU 直接执行解包出的内核，未模拟小米 bootloader 或 AVB。输出的 .img 没有原厂签名。仅在有独立恢复手段的硬件实验室评估后续验证，切勿分发为可刷版。
