CH32-FT232 预编译固件 / Prebuilt firmware

预设 / Preset: 20PINOUT
固件文件 / Firmware file: CH32_FT232_20PINOUT.hex
烧录目标 / Target MCU: CH32V203G6U6 (CH32V20x_D6)
格式 / Format: Intel HEX
Flash 起始地址 / Flash origin: 0x00000000 (addresses included in HEX)
构建时间 / Built: 2026-11-29 22:31:40 CST (UTC+08:00)
源码基线 / Source base revision: 68640af9377530cda312fbb51682ddab5293e643
HEX SHA-256: edd6241837660ff1d3b246965695614db8b3b2e3e43a23b8b1df6205274c1922

引脚配置 / Pin configuration
以下 PA/PB 名称均为 CH32 MCU 的 GPIO，不是 FPGA 管脚号或排针序号。
PA/PB names below are CH32 MCU GPIO names, not FPGA pin numbers or header positions.
Directions are viewed from the CH32 MCU.

JTAG TCK : PA6  输出 / Output -> target TCK
JTAG TMS : PA5  输出 / Output -> target TMS
JTAG TDI : PA4  输出 / Output -> target TDI
JTAG TDO : PA2  输入 / Input  <- target TDO
UART TX  : PB6  输出 / Output -> target UART RX
UART RX  : PB7  输入 / Input  <- target UART TX
USB D-   : PA11
USB D+   : PA12
GND      : 与目标板共地 / Common ground with target board

功能配置 / Enabled features
UART: USART1, 115200 8N1，转发开启 / forwarding enabled
运行灯 / Run LED: OFF
运行灯引脚 / Run LED pin: PA15，低电平点亮；本固件关闭 / PA15, active low; disabled in this image
JTAG ACM 调试 / JTAG ACM trace: OFF
USB 串号时间戳 / USB serial timestamp: OFF
USB 串号 / USB serial number: CH32_FTDI_000000000000

构建使用项目默认参数（-Og）；可直接使用支持 Intel HEX 的工具烧录，无需重新编译。
Built with the project's default compiler settings (-Og). Flash with an Intel HEX-capable programmer; recompilation is unnecessary.
请按实际 GPIO 接线选择预设。需要修改引脚时，再使用 PinSelectGUI 自定义并重新编译。
Select the preset matching your actual GPIO wiring. Use PinSelectGUI and rebuild only if you need different pins.

构建检查 / Build checks
编译与链接通过；全部 HEX 记录校验和通过；HEX Flash 数据与 ELF 一致。
Compilation and linking passed. All HEX record checksums passed. HEX Flash data matches the ELF.
FLASH: 19828 / 32768 bytes
RAM: 8752 / 10240 bytes
