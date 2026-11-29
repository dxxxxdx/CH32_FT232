# Gowin FPGA Development Boards

[简体中文](hardware.md) | English

Two Gowin FPGA development boards are now released. **Hardware regression testing has been completed.**

## Hardware project and building your own boards

The JLCEDA project file is included in this directory and can be used to order PCBs:

- [JLCEDA project file](ProPrj_Gowin-Board_2026-11-29.epro2)

The BOM has not been optimized. Some components were simply picked from the LCSC catalog. If you plan to use SMT assembly, review the BOM and check that the component choices make sense first.

**Choose the correct firmware when making your own boards! The two boards use different GPIO assignments, so select the matching board configuration.** You can use the [prebuilt HEX files and pinout notes](../readme_en.md#prebuilt-firmware) directly, and rebuild only if you need custom pins. Of course, you can also change the hardware.

## 1K board

Designed as an alternative to Tang Nano 1K for digital logic experiments with very small LUT requirements and simple FPGA designs.

The demo uses a **Brainfuck soft core to drive a WS2812 LED**.

- Reference soft core: [GowinFPGA_UARTExtendBoard / FPGAEXAMPLE](https://github.com/dxxxxdx/GowinFPGA_UARTExtendBoard/tree/main/FPGAEXAMPLE)
- Planned addition: a small display for showing UART output in real time.

![1K development board](1k.jpg)

![Brainfuck LED demo running on the 1K board](1k-bfcore.jpg)

## 9K board

The demo uses **PicoRV32 and a custom GPU for fast HDMI refresh**.

This board can serve as a replacement for Tang Nano 9K in most cases. Its HDMI physical-layer pin assignments match those of Tang Nano 9K.

- Reference soft core: [GW1N9-PicoRV32](https://github.com/dxxxxdx/GW1N9-PicoRV32)

![9K development board](9k.jpg)

![PicoRV32 and GPU demo running on the 9K board](9k-GPU.jpg)

## A few personal notes

There is, admittedly, rather a lot of AI-generated code in this project. Please do not judge my personal taste in software by the MCU code in this programmer :)

Seeing Gowin repost someone else's project on X made me a little impatient to release mine.

If someone gets Linux running on one of my boards, that would absolutely make my day.
