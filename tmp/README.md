# ST7735S 屏幕驱动参考

来源：`/home/dxxdx/gitProj/GowinFPGA_UARTExtendBoard/MCU`。

本目录保存原工程的 10 个文件，复制时未修改源码，供后续为 CH32V203G6U6 接入屏幕时参考。当前未加入 CH32_FT232 的构建。

## 文件

| 文件 | 用途 |
| --- | --- |
| `dev/st7735s.c`、`dev/st7735s.h` | ST7735S 初始化、显示窗口、RGB565 填色和硬件滚动 |
| `dev/st7735s_HW.c` | CH32X035 的 GPIO、SPI1 发送、DMA1 通道3及其中断处理，后续需要适配 |
| `dev/displayer.c`、`dev/displayer.h` | 文字队列、字符绘制、换行和滚屏 |
| `dev/ascii_font.c`、`dev/ascii_font.h` | ASCII 字库，5×7 字形绘制到 8×8 字符格 |
| `reference/BSP/BSP.c`、`reference/BSP/BSP.h` | 原板 GPIO、SPI、DMA 初始化参考；包含整板配置 |
| `reference/main.c` | 原工程的行缓冲定义、DMA 中断使能、初始化和轮询调用参考 |

屏幕参数：80×160 像素、RGB565；原驱动窗口偏移 X=26、Y=1，GRAM 高度按 162 行处理。文字区为 10 列、20 行。

## 原工程接线和资源

| 信号 | 原工程引脚或资源 |
| --- | --- |
| CS | PA4 |
| SCK | PA5，SPI1 |
| MOSI / SDA | PA7，SPI1 |
| DC | PB1 |
| RST | PB0 |
| 像素发送 | DMA1_Channel3，16 位、普通模式 |
| DMA 中断 | DMA1_Channel3_IRQHandler |

SPI 使用单线发送、Mode 0、MSB first、时钟二分频；初始化用 8 位传输，运行期切换为 16 位。原板将 PA6 配为 MISO 输入，屏幕驱动不读取它。

`line_buffer` 由原 `main.c` 定义：640 个 `uint16_t`，占 1280 字节，4 字节对齐；屏幕驱动与文字层共用。文字队列另占 1024 字节，不需要整屏帧缓冲。

## 原初始化顺序

1. 配置 GPIO、SPI1。
2. 配置 DMA1_Channel3，目标地址为 `SPI1->DATAR`，使用 16 位传输。
3. 清除 DMA 标志，开启完成/错误中断及对应 IRQ。
4. 调用 `ST7735S_Init(&st7735s)`。
5. 调用 `Displayer_Init`、`Displayer_Clear`。
6. 用 `Displayer_EnqueueChar` 或 `Displayer_Enqueue` 入队，在主循环调用 `Displayer_Poll`。

## 接入 CH32_FT232 时需要处理

- 原硬件层包含 `ch32x035.h`，需要按 CH32V203 的库、时钟和中断配置适配。`reference/` 中的整板 GPIO 配置和 USB/UART 主循环只供查阅。
- 当前 `22PINOUT` 的 JTAG 使用 PA4、PA5、PA6、PA7，与原屏幕接线重叠，需要先确定新接线并统一放入板级配置。现有 UART 使用 DMA1 通道4/5；原屏幕使用通道3，编号不重叠，最终路由仍应按选定的 SPI 外设确认。
- 原初始化延时是 `Delay_Static` 的软件空循环，需要按目标时钟确认屏幕复位和退出休眠的等待时间。
- 保留单一、静态的行缓冲所有者。原文字层会在绘制后启动异步 DMA；后续复用或改写行缓冲前，需要确认上一次 DMA 已结束。
- 原 DMA 错误分支只清标志和停通道，没有恢复驱动的忙状态；正式接入时应将错误转换为明确状态，避免后续发送一直等待。

这里只整理原驱动和依赖参考，尚未进行 CH32V203 移植、构建或实机验证。
