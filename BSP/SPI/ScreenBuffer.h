//
// Created by dxxdx on 2026/11/30.
//

#ifndef CH32_FT232_SCREENBUFFER_H
#define CH32_FT232_SCREENBUFFER_H

#include "ch32v20x.h"
#include "boardtype/BoardConfig.h"

/* 默认接线取自 Netlist_Schematic1_1_2026-11-30.enet 的 U1/FPC1。
 * CS/DC/RST 可由板型头预先定义整组 PORT、PORT_CLOCK、PIN；未指定时用网表值。
 * SCK/MOSI 固定使用 SPI1 重映射的 PB3/PB5，不提供其它引脚选择。
 */
#ifndef SPI_UART_SCREEN_RST_PORT
#define SPI_UART_SCREEN_RST_PORT GPIOA
#define SPI_UART_SCREEN_RST_PORT_CLOCK RCC_IOPAEN
#define SPI_UART_SCREEN_RST_PIN  (13U) /* scrrst：U1.21 -> FPC1.3 */
#endif
#ifndef SPI_UART_SCREEN_DC_PORT
#define SPI_UART_SCREEN_DC_PORT  GPIOA
#define SPI_UART_SCREEN_DC_PORT_CLOCK RCC_IOPAEN
#define SPI_UART_SCREEN_DC_PIN   (14U) /* scrdc：U1.22 -> FPC1.4 */
#endif
#ifndef SPI_UART_SCREEN_CS_PORT
#define SPI_UART_SCREEN_CS_PORT  GPIOB
#define SPI_UART_SCREEN_CS_PORT_CLOCK RCC_IOPBEN
#define SPI_UART_SCREEN_CS_PIN   (4U)  /* scrcs：U1.25 -> FPC1.8 */
#endif

#define SPI_UART_SCREEN_SCK_PORT GPIOB
#define SPI_UART_SCREEN_SCK_PORT_CLOCK RCC_IOPBEN
#define SPI_UART_SCREEN_SCK_PIN  (3U)  /* U1.24 -> R4 22Ω -> scrsck -> FPC1.6 */
#define SPI_UART_SCREEN_MOSI_PORT GPIOB
#define SPI_UART_SCREEN_MOSI_PORT_CLOCK RCC_IOPBEN
#define SPI_UART_SCREEN_MOSI_PIN (5U)  /* scrsda：U1.26 -> FPC1.5 */

/* 根据实际端口计算占用，控制脚改端口后不再保留旧端口上的同名引脚。 */
#if SPI_UART_SCREEN
#define SPI_UART_SCREEN_PIN_ON_PORT(port_, signal_) \
    (((port_) == SPI_UART_SCREEN_##signal_##_PORT) ? \
         (1UL << SPI_UART_SCREEN_##signal_##_PIN) : 0UL)
#define SPI_UART_SCREEN_RESERVED_MASK(port_) \
    ((uint16_t)(SPI_UART_SCREEN_PIN_ON_PORT(port_, RST) | \
                SPI_UART_SCREEN_PIN_ON_PORT(port_, DC) | \
                SPI_UART_SCREEN_PIN_ON_PORT(port_, CS) | \
                SPI_UART_SCREEN_PIN_ON_PORT(port_, SCK) | \
                SPI_UART_SCREEN_PIN_ON_PORT(port_, MOSI)))
#else
#define SPI_UART_SCREEN_RESERVED_MASK(port_) ((uint16_t)0U)
#endif
#define SPI_UART_SCREEN_GPIOA_RESERVED_MASK SPI_UART_SCREEN_RESERVED_MASK(GPIOA)
#define SPI_UART_SCREEN_GPIOB_RESERVED_MASK SPI_UART_SCREEN_RESERVED_MASK(GPIOB)

/* PB3 的 SPI 时钟要求释放 JTAG-DP；控制脚占用 PA13/PA14 时还须释放 SW-DP。
 * GPIO 与运行灯共用这一编译期值，避免运行灯初始化又恢复屏幕占用的调试脚。
 */
#define SPI_UART_SCREEN_SWJ_REMAP_VALUE \
    ((uint32_t)((SPI_UART_SCREEN_GPIOA_RESERVED_MASK & ((1UL << 13U) | (1UL << 14U))) \
                    ? AFIO_PCFR1_SWJ_CFG_DISABLE : AFIO_PCFR1_SWJ_CFG_JTAGDISABLE))

typedef struct ScreenBuffer ScreenBuffer;

#if SPI_UART_SCREEN
extern const ScreenBuffer ScreenBuffer0;
/* GPIO 就绪后初始化屏幕，必须在 UART 启动接收与 SystemTimebase_Init 之前完成。 */
void ScreenBuffer_Init(const ScreenBuffer *self);
/* 主循环从 UART 的独立屏幕读取位置入队，再推进一个字符；不依赖 USB 连接状态。 */
void ScreenBuffer_Poll(const ScreenBuffer *self);
#endif

#endif //CH32_FT232_SCREENBUFFER_H
