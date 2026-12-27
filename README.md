# 6.12 for zircon

给我的 Redmi Note 13 Pro+ 刷了个 17T 的移植包，进设置一看，安卓 17。

然后手欠敲了个

```console
$ uname -r
5.15.194-android13-8-00038-g853eb7b6b965-ab15936612
```

怎么还有人没从安卓 13 毕业啊（

寻思着给它整个 6.12，拆开底包一数，光 ko 去完重就有 412 个。

~~突然觉得 5.15 也挺好的~~

---

**别刷，真没上机。** 现在能编出 `Image.lz4`，在 QEMU 里拿[自己写的 init](tools/probe.c) 跑了下，zram 能加载。离进系统还早。

先弄 UFS。有玩 6886 的佬知道 zircon 的 LK 跳内核前会不会给 UFS 下电吗？我[这块](kernel/drivers/pmdomain/mediatek/mt6886-ufs.c)还指望着它开着。手上有原厂开机串口 log 的话，求个 LK 末尾那几行，打码发 [issue](https://github.com/Eason206/6.12-kernel-for-zircon/issues) 就行，感谢。

[编译](docs/build.md) / [6.12 源码](https://github.com/aosp-mirror/kernel_common/commit/105b5745f1d771060aa9fb7f75821f69bb2298fd) / [小米开源的 5.15](https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/7fa406d0629b399747a34967851e429738a4ca17)
