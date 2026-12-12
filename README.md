# EOS 6D CAF Lab · 实验版

用于研究第一代 Canon EOS 6D 录像连续对焦的 C99 控制器。它接收实时画面的亮度样本和镜头状态，计算下一次对焦步进。这个公开版本可以在电脑上编译、运行和修改。

**[R11 实验版 · v0.3.0-alpha.1](https://github.com/derivedzyz/eos6d-caf-lab/releases/tag/v0.3.0-alpha.1)** 仅面向第一代 EOS 6D，基于 1.1.8，运行时不依赖魔灯。发行页提供 `6DCAFR11.FIR`、源码包、SHA-256 校验清单和测试记录。刷写前请阅读 [R11 改动与实测步骤](docs/R11.md)。机身能否接受更新、正常启动和持续跟焦尚未实测。刷写失败可能导致相机无法启动，恢复流程尚未验证。

R11 处理了取景暂停通知先于录像通知到达的情况。镜头响应较慢时，控制器会提前判断是否重新对焦。中央区域亮度正常但缺少纹理时，镜头会停住并等待有效画面。九组模拟中，焦点与目标相差不超过一个模拟步长的采样占比由 60.3% 提高到 83.7%。实拍清晰率和具体镜头兼容性仍待验证。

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

在仓库根目录运行 `make -s benchmark` 可输出 R11 在 24、25、30 帧/秒和三种镜头响应延迟下的九组 CSV 数据。发行附件 `R11-AF-source.zip` 还包含 R10 的对照代码。进入解压后的目录即可用同一测试程序比较两个版本。

```sh
mkdir -p build
cc -std=c99 -O2 -Ibaseline-r10/include baseline-r10/src/caf6_service.c tests/compare_video.c -o build/r10
cc -std=c99 -O2 -Iinclude src/caf6_service.c tests/compare_video.c -o build/r11
./build/r10
./build/r11
```

完整 ARM 集成测试需要本地研究环境中的原厂映像，发行页附有 86 项测试的记录。

## 为什么要等镜头空闲

机身收到一次移动的完成通知时，镜头可能还在报忙。此时若立即恢复清晰度采样，过渡帧会影响下一步判断。在默认配置下，控制器等到空闲后，再等待至少 200 毫秒和三个新帧。若完成通知后持续报忙达到 1500 毫秒，控制器停止这次跟焦。

120 秒的闭环测试依次给出四个目标位置，让模拟镜头轮流延迟 280、520、900 毫秒恢复空闲。此版本发出 30 次步进，每段最后 10 秒内都曾到达距目标一个模拟步长以内。该结果衡量能否重新接近目标。实拍画面的清晰率、拉风箱幅度、镜头噪声及各型号兼容性仍待测量。

## 源码与参考

机身工作任务见 [caf118_worker.c](src/caf118_worker.c)，菜单接入见 [caf118_movie_menu.c](src/caf118_movie_menu.c)，启动与 RAM/ROM 放置见 [caf118_boot.c](src/caf118_boot.c) 和 [extension.ld](extension.ld)。使用 GNU Arm Embedded 10.3 可编译与 R11 封装所用扩展一致的二进制。

```sh
ARM_BINPATH=/path/to/gcc-arm-none-eabi-10.3-2021.10/bin bash build-arm.sh
```

输出 `build/caf118_extension.bin` 是中间扩展，不能直接放卡更新。完整 FIR 需原厂映像和本地封装工具；本仓库的脚本只复现扩展及电脑测试。发行附件中的 `release.json` 记录扩展、FIR 和源码版本的对应关系。

清晰度度量和搜索算法见 [caf_core.h](include/caf_core.h)，状态机见 [caf6_service.c](src/caf6_service.c)，命令和回报处理见 [caf6_app.c](src/caf6_app.c)。测试中的发送函数和镜头模型可作为调用示例。[应用层测试](tests/test_app.c) · [闭环测试](tests/test_service.c)

EF 触点上的字节应答、机身软件的命令回显、镜头移动后的画面清晰度分别描述通信的不同阶段。公开的总线实测使用 EOS 600D 和 EF-S 18–55mm IS II，适合了解通信时序。本项目的机身研究基线为第一代 EOS 6D 1.1.8。[EF 协议实测](https://gist.github.com/marcan/858c242db2fc595da1e0bb70a05192fc/ee3eadda622310f6444e91a9a0cadd6d9aba2662) · [开源镜头控制参考](https://github.com/reticulatedpines/magiclantern_simplified/blob/142472e95054d73640f50789ac0fd66325499d82/src/lens.c) · [佳能 EOS 6D 说明书](https://gdlp01.c-wss.com/gds/7/0300009627/05/EOS_6D_Instruction_Manual_EN.pdf)

本项目由社区独立开发，与佳能无隶属关系。控制器及测试沿用 GPL-2.0-or-later 许可。[许可证](COPYING)
