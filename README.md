# EOS 6D CAF Lab · 实验版

用于研究第一代 Canon EOS 6D 录像连续对焦的 C99 控制器。它接收实时画面的亮度样本和镜头状态，计算下一次对焦步进。这个公开版本可以在电脑上编译、运行和修改。

**v0.2.0-alpha.1 / R10 是实验固件预发布。** 下载页提供 `6DCAFR10.FIR`，目标为第一代 EOS 6D、1.1.8 固件基线。实际机身接受更新、重启和录像跟焦仍待实测。刷写可能导致相机无法启动，恢复流程尚未验证。安装和测试步骤见 [R10 安装说明](docs/R10-install.md)。

此版本纳入机身适配器、原厂菜单接入和启动扩展源码。通过 `make test` 可复现电脑上的三组控制器测试。ARM 集成测试使用本地研究环境中的原厂映像，测试结果随发行包提供。

## 运行测试

需要 GNU Make、C99 编译器和 POSIX shell。在 Linux、macOS 或装有 GCC 和 Make 的 Windows MSYS2 终端运行：

```sh
make test
```

命令会编译并执行三个测试程序。任一断言失败都会返回非零状态。测试数据由程序生成，无需连接相机或下载固件。

| 测试 | 核对的行为 |
| --- | --- |
| `test_core` | 从 UYVY 画面计算清晰度，对焦搜索是否收敛，目标移动后能否重新搜索 |
| `test_service` | 镜头报忙时等待，恢复空闲后等待稳定画面，处理超时、限位以及录像切换 |
| `test_app` | 将菜单请求和镜头回报交给控制器，核对命令回显、完成通知及异常顺序 |

## 为什么要等镜头空闲

机身收到一次移动的完成通知时，镜头可能还在报忙。此时若立即恢复清晰度采样，过渡帧会影响下一步判断。在默认配置下，控制器等到空闲后，再等待至少 200 毫秒和三个新帧。若完成通知后持续报忙达到 1500 毫秒，控制器停止这次跟焦。

120 秒的闭环测试依次给出四个目标位置，让模拟镜头轮流延迟 280、520、900 毫秒恢复空闲。此版本发出 30 次步进，每段最后 10 秒内都曾到达距目标一个模拟步长以内。该结果衡量能否重新接近目标。实拍画面的清晰率、拉风箱幅度、镜头噪声及各型号兼容性仍待测量。

## 源码与参考

机身工作任务见 [caf118_worker.c](src/caf118_worker.c)，菜单接入见 [caf118_movie_menu.c](src/caf118_movie_menu.c)，启动与 RAM/ROM 放置见 [caf118_boot.c](src/caf118_boot.c) 和 [extension.ld](extension.ld)。使用 GNU Arm Embedded 10.3 可编译与 R10 封装所用扩展一致的二进制：

```sh
ARM_BINPATH=/path/to/gcc-arm-none-eabi-10.3-2021.10/bin bash build-arm.sh
```

输出 `build/caf118_extension.bin` 是中间扩展，不能直接放卡更新。完整 FIR 需原厂映像和本地封装工具；本仓库的脚本只复现扩展及电脑测试。发行附件中的 `release.json` 记录扩展、FIR 和源码版本的对应关系。

清晰度度量和搜索算法见 [caf_core.h](include/caf_core.h)，状态机见 [caf6_service.c](src/caf6_service.c)，命令和回报处理见 [caf6_app.c](src/caf6_app.c)。测试中的发送函数和镜头模型可作为调用示例。[应用层测试](tests/test_app.c) · [闭环测试](tests/test_service.c)

EF 触点上的字节应答、机身软件的命令回显、镜头移动后的画面清晰度分别描述通信的不同阶段。公开的总线实测使用 EOS 600D 和 EF-S 18–55mm IS II，适合了解通信时序。本项目的机身研究基线为第一代 EOS 6D 1.1.8。[EF 协议实测](https://gist.github.com/marcan/858c242db2fc595da1e0bb70a05192fc/ee3eadda622310f6444e91a9a0cadd6d9aba2662) · [开源镜头控制参考](https://github.com/reticulatedpines/magiclantern_simplified/blob/142472e95054d73640f50789ac0fd66325499d82/src/lens.c) · [佳能 EOS 6D 说明书](https://gdlp01.c-wss.com/gds/7/0300009627/05/EOS_6D_Instruction_Manual_EN.pdf)

本项目由社区独立开发，与佳能无隶属关系。控制器及测试沿用 GPL-2.0-or-later 许可。[许可证](COPYING)
