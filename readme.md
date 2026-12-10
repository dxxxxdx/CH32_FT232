# CH32-FT232

简体中文 | [English](readme_en.md)

这是一个用 CH32 模拟 FT232/FT2232、给 FPGA 当下载器用的小项目。

项目的目标很朴素：两块钱能解决的烧录器，就直接板载或者随手丢一个，没必要整得太贵。

## 预编译固件

下面三份 HEX 可直接烧录到 **CH32V203G6U6**，无需自行编译。按实际 GPIO 接线选择预设，完整配置见旁边的 TXT：

| 目录 / 预设 | TCK | TMS | TDI | TDO | 下载 | 引脚说明 |
| --- | --- | --- | --- | --- | --- | --- |
| config1 / 20PINOUT | PA6 | PA5 | PA4 | PA2 | [HEX](HEX/config1/CH32_FT232_20PINOUT.hex) | [TXT](HEX/config1/README.txt) |
| config2 / 22PINOUT | PA6 | PA7 | PA5 | PA4 | [HEX](HEX/config2/CH32_FT232_22PINOUT.hex) | [TXT](HEX/config2/README.txt) |
| config3 / SCREENSHOW20PINOUT | PA6 | PA5 | PA4 | PA2 | [HEX](HEX/config3/CH32_FT232_SCREENSHOW20PINOUT.hex) | [TXT](HEX/config3/README.txt) |

三版均开启 **PB6/TX、PB7/RX，115200 8N1** 串口转发，关闭 ACM 调试和 USB 串号时间戳。config1/config2 关闭屏幕和运行灯；config3 按板型默认开启屏幕和运行灯，FPGA UART 数据同时送屏幕和电脑串口。需要自定义引脚时，再使用 PinSelectGUI 并重新编译。


## UART 转发代码


本项目自带usb转uart，一般linux上面叫ttyACMxxx

还有屏幕（可以关掉这个功能）可以用于没有电脑时打印字符串到屏幕（貌似有点小问题比如会有黑行）

可以在字模里面自己加点好看的玩意用fpga通过uart链接这块屏幕（自己让ai加，ascii字符其实有不少空位的）

SPI速度可以再提高

uart和spi屏幕都是可选项，通过/PinSelectGUI自己选（如果这个gui遇到跨平台问题就给ai看一眼，它可以自己写cmake配置的）

spi屏幕是80*160的，横屏，如果需要竖屏可能得自己让ai改缓冲区刷写格式和驱动函数，不过这个对ai大人就像小学数学题

## 你需要知道的

1. 推荐型号是 **CH32V203G6U6**，目前不需要外部晶振。同为 CH32V203 的其他型号应该也能跑，不过 Flash、RAM、中断表和外设可能有区别，换型号时自己核对一下。

2. USB 用的是 CH32 自带的 USBD 物理层。换成其他 USB 外设当然也能移植，但端点缓冲区、枚举、短包和空包这些东西得重新适配，挺折磨人的。

3. USB BSP 这一层耦合比较重，我也不喜欢一大坨代码，不过 USB 枚举本来就是个烦人的状态机，强行拆开不一定更好看。

4.
    想写自己的配置？请去 /PinSelectGUI ,如果你连python环境都配不好，那么估计接下来你也编译不出来固件
    当然，你让ai帮你动手是最省事的
    TCK、TDI、TMS 尽量放在同一个 GPIO 端口。TDO 也别悬空，没接目标时至少保证它有个稳定的空闲高电平。

5. USB 串口固定为 **115200 8N1**，RX/TX 都走 DMA，缓冲区各 512 字节。UART 可以在编译时二选一，也可以禁用
    但是谁不喜欢免费的uart呢，反正还有那么大ram

6. LED自己配好就行，钩子都可以用

7. 已经在 Gowin GW1NZ-1，还有GW1N-9 上试过，linux 版 Gowin Programmer 可以直接烧 SRAM 和片内 Flash，`openFPGALoader` 也能正常烧：

   ```bash
   openFPGALoader -c ft2232 --detect
   ```

8. Linux 版 Gowin Programmer 的兼容性比较玄学，而且GUI经常缩成魔丸，尤其是新发行版。仓库里留了一个 [`gowin-ubuntu26-startprogrammer.sh`](gowin-ubuntu26-startprogrammer.sh)，需要时可以拿去看日志或者绕一下它的 USB 问题。

9. JTAG/MPSSE 的 USB 接收队列为 **4 KiB**，发送队列为 **512 B**，均静态分配。接收侧先缓存一批，再关中断连续执行；短包、队列不足容纳下一包或末包后空闲 2 ms 时开始执行。这个机制参考了 BL702，避免每个 64 字节 USB 包都打断 Flash 编程。USB 端点包长仍为 64 字节，UART 缓冲区另计；剩余 RAM 以链接器输出为准。

10. 如果 bitstream 很大或者经常烧 Flash，速度就别抱太高期待了。目前没有做 SPI 直连加速，主打一个能用。

11. JTAG/MPSSE 部分大量参考了 Sipeed 的 BL702 模拟 FT232 方案。

12. 这个项目有不少代码是 Agent 写的，我负责需求、架构和上板验证。别误会，不是作者只会写成这样，主要是不想把人生耗在一个两块钱烧录器上。

13. 示波器实测2mhz的tck速度，真的一点不慢了，牛逼克拉斯144mhz主频爆杀stm32可不是闹着玩的

14. ai写了个led服务，没特别测试过，想点灯自己接钩子就好了

15. Windows 兼容性回归测试已通过，Windows 和 Linux 均可正常烧录。

17. 当前 `windows-fix` 分支保留 `SCREENSHOW20PINOUT` 的 CDC UART 和屏幕，其余枚举字段向 BL702 对齐，串号固定为 `BL702_FTDI_000000000000`。可在 PinSelectGUI 的“编译选项”里重新开启串号时间戳。固件更新可以用 wchisp 通过 USB 烧录。

18. 有5个star我会开源两个开发板的pcb文件

> **最后提醒：**目前 JTAG 频率调节还不支持，上位机设置的速度会被直接忽略；MPSSE 指令也没有全部实现，只覆盖了现阶段实际用到的下载流程。换软件、换芯片或者玩冷门命令之前，先默认这里欠支持。
