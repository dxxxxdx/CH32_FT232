# 板级配置

硬件差异统一由 `boardtype` 定义。应用和驱动包含 `boardtype/BoardConfig.h`，GPIO 初始化接口使用 `boardtype/BoardGpio.h`。原 GPIO/UART/LED 配置头和默认引脚兜底已移除。

## 配置入口

正常固件只从项目根目录的 `userconfig.cmake` 取得硬件需求。运行 `python3 PinSelectGUI/pinselect.py`，选择预设或自定义后保存；首次打开默认为 20PINOUT，已有文件则恢复保存值。没有配置文件时 CMake 报错，不会偷偷使用某个板型。

```text
PinSelectGUI → userconfig.cmake → CMake 校验并打印
  ├─ 20PINOUT / 22PINOUT / SCREENSHOW20PINOUT → 独立板型头
  └─ CUSTOM → 构建目录/generated/userBoardConfig.h
                     ↓
             boardtype/BoardConfig.h
                     ↓
             GPIO / UART / USB / LED
```

| 文件 | 职责 |
| --- | --- |
| `BoardConfig.h` | 唯一板型选择、必需定义及引脚范围检查 |
| `20pinout.h` / `22pinout.h` | 完整硬件预设，也是 GUI 显示预设的来源 |
| `UserBoard.h` / `UserBoardConfig.h.in` | 自定义板型入口及生成头模板 |
| `Ch32V203Usart1Pb67.h` | USART1、PB6/PB7、DMA1 通道 5/4、RX IRQ |
| `Ch32V203Usart2Pa23.h` | USART2、PA2/PA3、DMA1 通道 6/7、RX IRQ |
| `BoardFeatures.h` | 功能约束及共用的线编码、缓冲常量 |
| `JtagTraceConfig.h` | 固件侧的 JTAG 调试开关，未显式开启时为关闭 |
| `BoardGpio.c/.h` | 静态 GPIO 对象及初始化、JTAG、USB 引脚执行 |

旧 `BOARD_TYPE`、`UART_FORWARD_PORT_SELECT` 和 `UART_FORWARD_ENABLE` CMake 选项不能覆盖文件选择。GPIO/DMA 驱动仍只读取统一 `BOARD_*` 宏；GUI 不直接改驱动和板型源码。

## 文件格式

20PINOUT 预设：

```cmake
set(USER_CONFIG_VERSION "1")
set(USER_BOARD_MODE "20PINOUT")
set(USER_USB_SERIAL_TIMESTAMP "ON")
```

预设只存板型名称和独立的时间戳开关，CMake 和 GUI 直接从对应板型头取得具体引脚。预设模式中附带自定义引脚字段会报错，避免显示的板型与实际引脚不一致。

自定义示例：

```cmake
set(USER_CONFIG_VERSION "1")
set(USER_BOARD_MODE "CUSTOM")
set(USER_USB_SERIAL_TIMESTAMP "OFF")
set(USER_JTAG_TCK "PA6")
set(USER_JTAG_TMS "PA5")
set(USER_JTAG_TDI "PA4")
set(USER_JTAG_TDO "PA0")
set(USER_UART_MODE "PA23")
```

字段格式为 `set(KEY "VALUE")`；支持空行和整行 `#` 注释。读取器仅解析这些数据，不执行配置文件里的 CMake 命令。重复键、未知键和缺失字段报错。

自定义 JTAG 只支持 PA0～PA7，四个信号必须互不重复。UART 为 `PA23`、`PB67` 或 `DISABLED`，使用 PA23 时 JTAG 不得占用 PA2/PA3。USB 固定 PA11/PA12，自定义板型没有运行灯定义。

## 构建

先按[项目构建说明](../../readme.md)设置 WCH 工具链路径。在 CLion 中直接构建 `CH32_FT232` 目标，无需单独设置板型参数。编译、产物生成和 WCH 分析完成后，日志末尾会打印本次固件实际采用的引脚配置。

```sh
cmake -S . -B build-user -DCOPY_ELF_TO_SOURCE=OFF
cmake --build build-user --target CH32_FT232 -j4
```

CMake 输出最终选择；配置文件加入重新配置依赖，GUI 保存后直接构建也会重新读取。只有 CUSTOM 模式生成硬件头，文件位于构建目录，不覆盖源文件；切回预设后删除旧的自定义头，改用现有板型头。`USER_USB_SERIAL_TIMESTAMP` 由 GUI 独立保存：`ON` 使用编译时的 UTC 时间，`OFF` 使用固定串号 `CH32_FTDI_000000000000`，旧配置缺少此项时默认 `ON`。串号由 CMake 独立生成，编译不需要启动 GUI 或调用 Python。

`SPI_UART_SCREEN`、`RUN_LED_ENABLE` 可在 GUI 配置，保存为 `USER_SPI_UART_SCREEN` 和 `USER_RUN_LED_ENABLE`（ON/OFF）；文件中的明确值优先于 CMake 缓存和命令行同名选项。旧文件缺少两项时兼容原命令行开关，新目录按板型默认值初始化。屏幕依赖 UART，UART 关闭时屏幕强制为 0。`JTAG_ACM_TRACE` 仍由 CMake 单独控制，启用时独占 CDC 并关闭实际 UART 和屏幕；UART 转发和 ACM 调试均关闭时不枚举 CDC 接口。

`SCREENSHOW20PINOUT` 与两个旧预设平级，定义在 `screenshow20pinout.h`。接线依据网表：JTAG TCK/TMS/TDI/TDO=PA6/PA5/PA4/PA2，UART TX/RX=PB6/PB7，屏幕 SCK/MOSI=PB3/PB5、CS/DC/RST=PB4/PA14/PA13。默认开启屏幕和 LED；LED3 阳极接 PA15、阴极经 R5 接地，使用高有效输出。接收钩子记录 SysTick，UART 新数据使它续亮 0.5 秒，主循环调用零长度钩子检查熄灯，不阻塞收发。旧 20PINOUT 的低有效心跳灯保持原配置。

FPGA 发到 PB7/RX 的 UART 数据同时供 CDC 串口和屏幕读取，两路各有独立的消费位置。USB 就绪后直接转发，不要求电脑串口工具置位 DTR；屏幕读取、USB 忙等待均不会推进另一端的读取位置。USB 未配置时仍可独立显示屏幕。

`BOARD_HAS_*` 仅声明硬件资源，`*_ENABLED` 决定本次是否使用。运行灯在 CMake 和未传入开关的独立编译中都默认关闭，不再因板上有灯而自动启用。固件头文件不依赖 `PinSelectGUI` 目录。

## 约束与扩展

板型选择宏 `BOARD_20PINOUT`、`BOARD_22PINOUT`、`BOARD_SCREENSHOW20PINOUT`、`BOARD_USER` 必须恰好有一个为 1。缺板型、缺必需引脚或启用不存在的资源时直接报错。

TCK/TMS/TDI 共用 `BOARD_JTAG_OUTPUT_PORT`，保证连续 DR32 输出的同端口约束。板型声明有 UART/LED 时，必须给全对应的引脚、外设、时钟、重映射及 DMA/IRQ 信息。UART 禁用的自定义配置不编译 UART 驱动。

新增固定预设时，在板型头给出硬件定义，再同步注册 CMake 读取器、GUI 预设名称和 `BoardConfig.h` 选择分支。扩展允许的自定义引脚范围时，应同时修改 GUI 和 CMake 的输入校验，并保证板级 GPIO 的约束。

UART 的 115200 8N1、512 B 收发缓冲、CDC 16 B 搬运粒度，以及 JTAG DR32 和等待时钟参数保持原值。PA23 路由沿用此前 USART2 实现的外设资源，新的自定义接线仍需上板验证。
