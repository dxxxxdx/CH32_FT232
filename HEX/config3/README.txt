CH32-FT232 预编译固件 / Prebuilt firmware

预设 / Preset: SCREENSHOW20PINOUT
固件文件 / Firmware file: CH32_FT232_SCREENSHOW20PINOUT.hex
烧录目标 / Target MCU: CH32V203G6U6 (CH32V20x_D6)
格式 / Format: Intel HEX
Flash 起始地址 / Flash origin: 0x00000000 (addresses included in HEX)
构建时间 / Built: 2026-12-10 13:35:28 UTC+08:00
源码分支 / Source branch: windows-fix
源码基线 / Base revision: 87ab8e22030761e54e466dce455ff3610ac19444
源码状态 / Source state: 当前工作区，包含未提交的 USB 兼容及 UART 双路输出修复 / current working tree including uncommitted USB compatibility and dual UART-output fixes
源码快照 SHA-256 / Source snapshot SHA-256: 19b31a2272b4a7f32bd1ec35fe0f1039c5bb5d40efad9171c870c407b5dbef71
HEX SHA-256: 303f2a4c4536aa54e7f3d0f247d7d61c5b0d59aba0ccc0d41384617ed86a4d09

引脚配置 / Pin configuration
以下 PA/PB 名称均为 CH32 MCU GPIO，不是 FPGA 管脚号或排针序号。
PA/PB names are CH32 MCU GPIOs, not FPGA pin numbers or header positions.
Directions are viewed from the CH32 MCU.

JTAG TCK : PA6 输出 / Output -> target TCK
JTAG TMS : PA5 输出 / Output -> target TMS
JTAG TDI : PA4 输出 / Output -> target TDI
JTAG TDO : PA2 输入 / Input <- target TDO
UART TX  : PB6 输出 / Output -> FPGA UART RX
UART RX  : PB7 输入 / Input <- FPGA UART TX
USB D-   : PA11
USB D+   : PA12
GND      : 与目标板共地 / Common ground with target board

功能配置 / Enabled features
UART: USART1, PB6/PB7, 115200 8N1，CDC 转发开启 / CDC forwarding enabled
屏幕 / Screen: ON
屏幕引脚 / Screen pins: SCK=PB3, MOSI=PB5, CS=PB4, DC=PA14, RST=PA13
运行灯 / Run LED: ON
运行灯引脚 / Run LED pin: PA15，高电平点亮 / active high
JTAG ACM 调试 / JTAG ACM trace: OFF
USB 串号时间戳 / USB serial timestamp: OFF
USB 厂商 / USB manufacturer: CH32VX
USB 产品 / USB product: JTAG Debugger
USB VID:PID: 0403:6010
USB 串号 / USB serial number: BL702_FTDI_000000000000
MS OS 2.0 描述符 / Descriptor: 46 B, WINUSB on interface 0

FPGA UART 数据同时送屏幕和电脑 CDC 串口，两路独立读取，不依赖 DTR。
FPGA UART bytes feed both the screen and the PC CDC port through independent readers; DTR is not required.

构建使用项目默认参数（-Og）。可直接使用支持 Intel HEX 的工具烧录。
Built with the project default compiler settings (-Og). Flash with an Intel HEX-capable programmer.
请按实际 GPIO 接线选择预设。需要修改引脚时使用 PinSelectGUI 后重新编译。
Select the preset matching your GPIO wiring. Use PinSelectGUI and rebuild for different pins.

构建检查 / Build checks
编译、链接通过，无编译警告；全部 1452 条 HEX 记录校验和通过；HEX Flash 数据与 ELF 一致。
Compilation and linking passed without compiler warnings. All 1452 HEX records passed checksum validation. HEX Flash data matches the ELF.
本轮未逐板烧录验证 / No per-board hardware flashing was performed in this build run.
FLASH: 23184 / 32768 bytes
RAM: 10204 / 10240 bytes（包含预留的 2048 B 栈 / includes the reserved 2048-byte stack）
