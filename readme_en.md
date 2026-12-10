# CH32-FT232

[简体中文](readme.md) | English

A small project that uses a CH32 to emulate an FT232/FT2232 and act as an FPGA programmer.

The goal is simple: if a programmer can be built for a couple of yuan, put it on the board or keep a spare around. It does not need to be expensive.

## Prebuilt firmware

These HEX files can be flashed directly to a **CH32V203G6U6**, with no compilation required. Select the preset matching your GPIO wiring; the accompanying TXT contains the complete configuration:

| Directory / preset | TCK | TMS | TDI | TDO | Download | Pinout |
| --- | --- | --- | --- | --- | --- | --- |
| config1 / 20PINOUT | PA6 | PA5 | PA4 | PA2 | [HEX](HEX/config1/CH32_FT232_20PINOUT.hex) | [TXT](HEX/config1/README.txt) |
| config2 / 22PINOUT | PA6 | PA7 | PA5 | PA4 | [HEX](HEX/config2/CH32_FT232_22PINOUT.hex) | [TXT](HEX/config2/README.txt) |
| config3 / SCREENSHOW20PINOUT | PA6 | PA5 | PA4 | PA2 | [HEX](HEX/config3/CH32_FT232_SCREENSHOW20PINOUT.hex) | [TXT](HEX/config3/README.txt) |

All three images enable UART forwarding on **PB6/TX and PB7/RX at 115200 8N1**, with ACM diagnostics and USB serial timestamps disabled. config1/config2 disable the screen and run LED; config3 enables both by default and sends FPGA UART data to the screen and PC serial port simultaneously. Use PinSelectGUI and rebuild if you need custom pins.

## What you should know

1. The recommended MCU is **CH32V203G6U6**. An external crystal is currently unnecessary. Other CH32V203 variants should also work, but Flash, RAM, interrupt vectors, and peripherals may differ. Check those differences before changing the MCU.

2. USB uses the CH32's built-in USBD hardware. Porting to another USB peripheral is possible, but endpoint buffers, enumeration, short packets, and zero-length packets all need to be adapted. It is a fairly painful job.

3. The USB BSP is tightly coupled. I am not a fan of a large block of code either, but USB enumeration is already an awkward state machine, and splitting it up for its own sake does not necessarily improve things.

4. Want your own pin configuration? Head to [PinSelectGUI](PinSelectGUI/). If getting Python set up is already a struggle, building the firmware probably will be too. Of course, asking an AI to help is the easiest route.

   Keep TCK, TDI, and TMS on the same GPIO port wherever possible. Do not leave TDO floating: even without a target connected, it should have a stable idle-high level.

5. The USB serial port is fixed at **115200 8N1**. Both RX and TX use DMA, with a **512-byte buffer each**. At build time, UART can use either of the two supported routes or be disabled entirely. But who does not like a free UART, especially with RAM to spare?

6. Configure the LED for your own hardware; the hooks are available.

7. Tested with **Gowin GW1NZ-1** and **GW1N-9**. On Linux, Gowin Programmer can program both SRAM and internal Flash, and `openFPGALoader` works as well:

   ```bash
   openFPGALoader -c ft2232 --detect
   ```

8. Compatibility with the Linux version of Gowin Programmer can be unpredictable, and its GUI often shrinks to a ridiculous size, especially on newer distributions. The repository includes [`gowin-ubuntu26-startprogrammer.sh`](gowin-ubuntu26-startprogrammer.sh) for inspecting logs or working around its USB issues.

9. The JTAG/MPSSE USB receive queue is **4 KiB**, and the transmit queue is **512 B**. Both are statically allocated. The receiver first buffers a batch, then disables interrupts while executing it continuously. Execution starts when a short packet arrives, the remaining queue space cannot hold another packet, or the last packet has been followed by **2 ms of idle time**. This approach is based on BL702 and avoids interrupting Flash programming after every 64-byte USB packet. USB endpoint packets remain 64 bytes; the UART buffers are separate. Check the linker output for remaining RAM.

10. For large bitstreams or frequent Flash programming, keep your speed expectations reasonable. Direct SPI acceleration is not implemented; the priority is having a programmer that works.

11. The JTAG/MPSSE implementation draws heavily from Sipeed's BL702-based FT232 emulation.

12. A fair amount of this project's code was written by agents. I handle the requirements, architecture, and testing on real hardware. Please do not assume this represents the limit of my own coding ability; I would simply rather not spend my life on a programmer that costs a couple of yuan.

13. Oscilloscope measurements show a **2 MHz TCK**. It really is not slow; that little **144 MHz** CH32 gives STM32 a run for its money.

14. An AI also wrote an LED service. I have not specifically tested it. If you want an LED, connect your own hooks.

15. Windows compatibility regression testing has passed. Programming works on both Windows and Linux.

17. The current `windows-fix` configuration keeps CDC UART and the screen on `SCREENSHOW20PINOUT`, aligns the remaining enumeration fields with BL702, and uses the fixed test serial `BL702_FTDI_000000000000`. You can re-enable build timestamps under **Build options** (`编译选项`) in PinSelectGUI. Firmware updates can be flashed over USB with **wchisp**.

18. If the project reaches **five stars**, I will release the PCB files for both development boards.

> **One last reminder:** JTAG frequency adjustment is not implemented. Speed settings from the host software are ignored. The MPSSE command set is also incomplete and covers only the programming flows used so far. Treat other tools, chips, or unusual commands as potentially unsupported.
