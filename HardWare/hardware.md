# 高云 FPGA 开发板

简体中文 | [English](hardware_en.md)

现公开两款高云开发板，**硬件回归验证已完成**。

## 硬件工程与复刻

嘉立创工程文件就在本目录下，可以直接拿去打板子：

- [嘉立创工程文件](ProPrj_Gowin-Board_2026-11-29.epro2)

BOM 尚未优化，有些元件就是随手从立创商城挑的。如果需要 SMT 贴片，建议先自行核对 BOM 的合理性。

**复刻时记得选择正确的固件！两款开发板的 GPIO 不一样，需要选择对应的板型配置。** 可直接使用[预编译 HEX 和引脚说明](../readme.md#预编译固件)，自定义引脚时再修改配置并编译。当然，你也可以改硬件。

## 1K 开发板

对标 Tang Nano 1K，适用于 LUT 资源需求很小的数电实验，以及一些简易 FPGA 逻辑。

演示使用 **Brainfuck 软核驱动 WS2812 点灯**。

- 参考软核：[GowinFPGA_UARTExtendBoard / FPGAEXAMPLE](https://github.com/dxxxxdx/GowinFPGA_UARTExtendBoard/tree/main/FPGAEXAMPLE)
- 后续计划：增加一块小屏幕，用于实时显示 UART 输出。

![1K 开发板](1k.jpg)

![1K 开发板运行 Brainfuck 点灯演示](1k-bfcore.jpg)

## 9K 开发板

演示使用 **PicoRV32 和自制 GPU，实现 HDMI 高速刷新**。

本开发板几乎可以代替 Tang Nano 9K，HDMI 物理层的管脚与 Tang Nano 9K 一致。

- 参考软核：[GW1N9-PicoRV32](https://github.com/dxxxxdx/GW1N9-PicoRV32)

![9K 开发板](9k.jpg)

![9K 开发板运行 PicoRV32 与 GPU 演示](9k-GPU.jpg)

## 碎碎念

至于本项目的 AI 含量，那确实有亿点点高。这个烧录器的单片机代码水平，请不要和本人实际代码品味挂钩（

因为我看高云在 X 上转了个别人的项目，所以说我也有点急了。

要是有好心人用我的板子实现 Linux，那我也是很感动了。

