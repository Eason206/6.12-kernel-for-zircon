# zircon · Android 16 启动实验

**仅限离线实验，不要刷机。** 目标是检查 Linux 6.12 与 Android 首阶段、动态分区和模块的衔接。未在手机上启动，未获小米签名，未验证图形加速、触控和恢复流程。QEMU 不模拟小米 bootloader、GPU、UFS 和安全环境。

## 实验记录

使用原厂 OS3.0.305.0.WNOCNXM 的 Android 16 系统、初始 ramdisk、DTB 和 DTBO。原先的 OS4 移植包主 vbmeta 未通过 avbtool 校验，本次结果不适用于该包。未经修改的原厂 /init 与该移植包的 init.real 具有相同 SHA-256。

- 复现旧 bootprof.ko 的模块结构冲突。重建首阶段加载表，加入 6.12 的 VirtIO、zram 与 Mali 依赖。重新生成 4 KiB 块的 vendor_dlkm，包含 110 个本次构建的模块。原来 233 个厂商模块的功能仍需逐项移植。
- 使用独立的 RSA4096 开发密钥签名 boot、vendor_boot、vendor_dlkm 与实验 vbmeta。实验顶层描述符保留 boot、vbmeta_system、vbmeta_vendor 的回滚索引位置 3、2、4。沿用原厂两条子链的公钥和签名。avbtool 对实验公钥、分区哈希及哈希树验证通过。此结果只对当前实验文件组合有效，不能证明设备信任开发公钥。
- QEMU virt 使用 TCG、max CPU、4 GiB 内存、VirtIO PCI 磁盘写时复制快照。原厂 init 成功加载 9 个签名模块，建立 9 张 dm-verity 表，启动第二阶段 init。32 位厂商自检通过，vold 启动。Boot HAL 退出，MiTEE KeyMint 初始化失败，系统等待 keystore2。没有启动到可操作桌面。
- Mali r38p1-01eac0 UK 1.18 使用按名字解析的 JOB、MMU、GPU 中断。已核对 CSF 固件头和模块载入。真实硬件需要 GPUEB 上电、固件运行及 EGL 和 Vulkan 测试。模拟器中的模块加载不能代替这些验证。

## 工具

[avb.py](avb.py) 只对已有的无页脚镜像副本签名，所需参数依次为 AOSP avbtool.py、权限为 0600 的独立实验 RSA4096 私钥、输入镜像和全新输出目录。分区几何仅对应这份实验底包。不会替换现有签名或设置验证关闭标志。输出公钥、AVB 信息和验证记录。不要把私钥提交到 Git 或发给测试者。

[check.py](check.py) 核对签名容器和虚拟机用的内核、ramdisk 和模块是否相同，并从日志提取启动进展。参数依次为实验分区目录、内核构建目录、拼接后的 ramdisk、串口日志和本地提取的 mali_csffw.bin。需要先使用 avbtool 验证签名。仓库不提供厂商固件或用户的 ROM。
