# CH32-FT232

简体中文 | [English](readme_en.md)

这是一个用 CH32 模拟 FT232/FT2232、给 FPGA 当下载器用的小项目。

项目的目标很朴素：两块钱能解决的烧录器，就直接板载或者随手丢一个，没必要整得太贵。

## 预编译固件

下面两份 HEX 可直接烧录到 **CH32V203G6U6**，无需自行编译。按实际 GPIO 接线选择预设，完整配置见旁边的 TXT：

| 目录 / 预设 | TCK | TMS | TDI | TDO | 下载 | 引脚说明 |
| --- | --- | --- | --- | --- | --- | --- |
| config1 / 20PINOUT | PA6 | PA5 | PA4 | PA2 | [HEX](HEX/config1/CH32_FT232_20PINOUT.hex) | [TXT](HEX/config1/README.txt) |
| config2 / 22PINOUT | PA6 | PA7 | PA5 | PA4 | [HEX](HEX/config2/CH32_FT232_22PINOUT.hex) | [TXT](HEX/config2/README.txt) |

两版均开启 **PB6/TX、PB7/RX，115200 8N1** 串口转发；运行灯、ACM 调试和 USB 串号时间戳均关闭。需要自定义引脚时，再使用 PinSelectGUI 并重新编译。

## ELF 内存占用

构建会生成 `CH32_FT232.elf`。如果 PATH 中能找到 `eanaly`，每次链接后会自动将该 ELF 交给分析器，在构建目录的 `elf_layout_output/` 下生成 `sections.csv`（段占用）和 `symbols.csv`（函数、变量占用）。未安装分析器时，固件仍可正常构建。

## UART 转发代码

- `BSP/uart_forward/uartDma.c`、`uartDma.h`：板级 USART/DMA 配置、RX/TX 环形缓冲和具体故障，接口均为普通函数。
- `BSP/uart_forward/uartForwardService.c`、`uartForwardService.h`：固定连接 UART 与 USB CDC，两个方向分别搬运；目标接收成功后才消费源数据，USB 未就绪时保持原有丢弃旧 UART 输入的策略。

CDC 直接使用 `ft232Usbd` 的字节收发接口，不再经过通用端口或适配层。函数注释说明用途、缓冲归属和调用条件；关闭转发后，主循环入口保留空实现。

`SPI_UART_SCREEN` 在旧板型默认关闭，独立新预设 `SCREENSHOW20PINOUT` 默认开启屏幕和接收灯。GUI 保存的 `USER_SPI_UART_SCREEN`、`USER_RUN_LED_ENABLE` 优先于 CMake 缓存；旧配置缺少这些项时，仍可用 `-DSPI_UART_SCREEN=1` 请求开启。只有 UART 转发启用时，固件中的屏幕宏才为 1，否则强制为 0。SCK/MOSI 固定为 SPI1 重映射的 PB3/PB5；CS/DC/RST 默认按网表使用 PB4/PA14/PA13，可在板型头覆盖整组端口、时钟和引脚配置。默认控制脚占用 PA13/PA14，因此启用时会关闭 MCU 的 SWD/JTAG 调试复用。`BoardGpio_Init` 统一准备 GPIO，`ScreenBuffer_Init` 在 UART 接收启动之前复位屏幕并清屏。

屏幕使用原 ST7735S 80×160 模组，现以 160×80 横屏打印；保留 `tmp/dev` 的 RGB565、5×7 ASCII 字库和 8×8 字符单元（20 列×10 行）。黑字白底，支持 CR/LF/TAB 和自动换行；满屏后回到顶部逐行覆盖，进入哪一行就先清哪一行，不增加历史字符缓存。NUL 不显示，其他非 ASCII 字节显示 `?`，不解析中文或 ANSI 终端指令。原 80×8 的 `uint16_t line_buffer` 完整保留（1280 B），其大小独立于横屏逻辑宽度；清行拆成两个 80×8 窗口，清屏用 20 个窗口，边缘不足一块时按实际像素数发送。内部 `ring[DISPLAYER_RING_SIZE]` 仍为 128 B，留一个空槽后可排队 127 字节。

主循环的数据路线是 `UART RX DMA → 独立屏幕读取位置 → 128 B 字符环 → 字形/分块绘图 → SPI1 TX DMA3`，与 USB 的读取位置共用原 512 B UART DMA 缓冲，不复制第二份大接收环。离线、USB 未配置或 CDC 未打开时，屏幕照常接收 FPGA 的固定 115200 8N1 日志；电脑打开 CDC 后两路分别读取，每个字节只显示一次。屏幕启用时用 DTR 判断电脑是否打开 CDC，未打开就丢弃 USB 那一路旧日志，USB 下发 UART 仍可使用；屏幕关闭时保留原转发行为。屏幕不会显示电脑发往 FPGA 的数据。

SPI1 单线发送、模式 0、MSB first，当前 144 MHz PCLK2 除 16 为 9 MHz；DMA1 通道 3 只搬像素，主循环查询 DMA 完成且 SPI 线空闲后才释放 CS/复用图像缓冲，不增加中断。UART 收发仍使用原 DMA 通道。字库和固定配置明确放在 Flash。暂不提供接收溢出恢复；连续满速输入或长时间 JTAG 操作时仍可能触发原 UART 接收故障，屏幕自身 DMA 错误保留在 `st7735s.state->status`，屏幕接收故障可查 `UartDma_RxScreenGetFault(&UartDma0)`。

横屏初始化设置 `MADCTL(0x36)=0xA0`（MY+MV，相对初版横屏旋转 180°），可见区偏移由竖屏的 `(26,1)` 交换为 `(1,26)`。`CASET/RASET` 按横屏逻辑坐标 `x=0..159、y=0..79` 设置窗口；硬复位恢复默认滚动起点，不再发送竖屏硬件滚动命令。控制器原生 GRAM 尺寸不会随旋转变化。寄存器定义见 [ST7735S 手册第 142 页](https://www.crystalfontz.com/controllers/uploaded/ST7735S_V1.3_20120620.pdf#page=142)。

在 GUI 选择 `SCREENSHOW20PINOUT` 并保存后，可单独建立屏幕构建目录，构建后会照常自动输出 eanaly 符号表：

```sh
python3 PinSelectGUI/pinselect.py
cmake -S . -B build-screen
cmake --build build-screen -j
```

关闭屏幕可在 GUI 取消勾选并保存，构建会自动重读配置；旧配置未保存功能项时也可用 `-DSPI_UART_SCREEN=0`。编译开关关闭时不链接屏幕模块、字库、图像缓冲或屏幕 RX 读取位置。

`SCREENSHOW20PINOUT` 的 LED3 为 PA15 高电平点亮，网表中其阴极经 R5 接地。`Hook_UartReceived` 内的静态 SysTick 记录实现收到新字节后亮 0.5 秒，持续接收会续时；主循环调用零长度钩子检查熄灯。该板的接收事件直接来自 UART DMA 写入进度，不依赖 USB 或屏幕队列是否已消费。旧 `20PINOUT` 心跳灯配置保持独立。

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

15. 垃圾windows兼容性还是有问题，我怀疑我的测试环境卡驱动了，linux已经都可以正常烧录了

17. 本项目编译时默认给 USB 串号带时间戳，可以在 PinSelectGUI 的“编译选项”里关闭，关闭后使用固定串号。固件更新可以wchisp直接usb烧录，不过这个应该就不用我教了，否则这点能力没有你确实不适合玩fpga

18. 有5个star我会开源两个开发板的pcb文件

> **最后提醒：**目前 JTAG 频率调节还不支持，上位机设置的速度会被直接忽略；MPSSE 指令也没有全部实现，只覆盖了现阶段实际用到的下载流程。换软件、换芯片或者玩冷门命令之前，先默认这里欠支持。
