# PinSelectGUI

图形化硬件配置入口，类似 menuconfig：选择配置并保存，随后由 CMake 独立编译。GUI 不调用 CMake，也不生成固件或时间戳。

## 运行与保存

需要 Python 3.9 或更新版本及 tkinter。在项目根目录运行：

```sh
python3 PinSelectGUI/pinselect.py
```

1. 没有 `userconfig.cmake` 时默认显示 **20PINOUT**；已有有效文件时恢复保存值。
2. 选择 **20PINOUT / 22PINOUT / SCREENSHOW20PINOUT** 使用完整预设，自定义控件保持隐藏。新屏幕板是独立预设，默认开启屏幕和接收指示灯。
3. 需要改引脚或禁用 UART 时，切换到“自定义”；初始值沿用刚才的预设。
4. 点击“保存配置”更新项目根目录的 `userconfig.cmake`。直接关闭窗口不会写文件。
5. “编译时在 USB 串号中加入时间戳”独立于板型。当前 `windows-fix` 配置关闭此项，串号固定为 `BL702_FTDI_000000000000`，重新编译不会改变串号；切换预设不会重置此开关。
6. “屏幕显示 FPGA 发来的 UART 日志”和“启用板载指示灯”会保存到配置文件，重新打开会恢复。切换预设时按所选板型的默认值重设这两项；禁用 UART 后屏幕实际关闭，没有 LED 的板型不能开启灯。

| 自定义项 | 可选值 |
| --- | --- |
| JTAG TCK、TMS、TDI、TDO | PA0～PA7，四个信号必须互不重复 |
| UART | PA2/TX＋PA3/RX、PB6/TX＋PB7/RX、禁用 |

选择 PA2/PA3 UART 后，JTAG 不得再占用 PA2/PA3。冲突会显示原因并禁用保存。USB 固定为 PA11/DM、PA12/DP，不在 GUI 中配置。

预设值来自 `BSP/boardtype/20pinout.h`、`22pinout.h` 和 `screenshow20pinout.h`，Python 不另存一套接线表；界面也会从头文件读取并显示屏幕和 LED 引脚。预设配置保存板型名称和功能开关，自定义配置另存全部 JTAG 引脚和 UART 模式。文件格式见[板级配置说明](../BSP/boardtype/README.md)。

`SCREENSHOW20PINOUT` 对应网表中的屏幕板：JTAG 为 PA6/PA5/PA4/PA2，UART TX/RX 为 PB6/PB7；屏幕 SCK/MOSI 固定 PB3/PB5，CS/DC/RST 为 PB4/PA14/PA13。LED3 为 PA15 高电平点亮，收到 FPGA UART 数据后亮 0.5 秒，再收到就重新计时；旧 `20PINOUT` 的低有效心跳灯配置保持独立。

## 保存后编译

按[项目构建说明](../readme.md)设置 WCH 工具链路径。在 CLion 中直接构建 **CH32_FT232** 目标，无需另传板型或引脚参数。也可以在项目根目录执行：

```sh
cmake -S . -B build-user -DCOPY_ELF_TO_SOURCE=OFF
cmake --build build-user --target CH32_FT232 -j4
```

保存新配置后，下一次构建会自动重新读取。缺文件、字段不全或引脚冲突会终止配置。构建日志末尾显示最终板型、引脚、功能开关和 ELF 路径。

GUI 不修改 `CMakeCache.txt`，而是保存 `USER_SPI_UART_SCREEN` 和 `USER_RUN_LED_ENABLE`（ON/OFF）。CMake 以文件中的明确选择为准，旧缓存或同名命令行开关不会覆盖 GUI 已保存的值；旧配置没有这两项时，仍可使用 `-DSPI_UART_SCREEN=1`、`-DRUN_LED_ENABLE=ON`，新构建目录使用板型默认值。20PINOUT 和 SCREENSHOW20PINOUT 有 LED 定义。`JTAG_ACM_TRACE` 仍单独由 CMake 控制，开启后独占 CDC 并关闭 UART 和屏幕。

普通构建不依赖诊断源码。启用 `JTAG_ACM_TRACE` 时需要另有 `diagnostics/jtagTrace.c` 和 `diagnostics/jtagTrace.h`；缺少时 CMake 会直接提示。

UART 固定为 115200 8N1。时间戳开关保存为 `USER_USB_SERIAL_TIMESTAMP`（`ON` / `OFF`），旧配置缺少此项时默认开启。开启后 USB 串号由 CMake 在构建时使用 UTC 秒级时间生成；保存配置不会提前生成或冻结串号。
