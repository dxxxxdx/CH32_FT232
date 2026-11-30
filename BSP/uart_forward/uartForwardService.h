#ifndef CH32_FT232_UART_FORWARD_SERVICE_H
#define CH32_FT232_UART_FORWARD_SERVICE_H

#include <stdint.h>

#include "boardtype/BoardConfig.h"

typedef enum
{
    UART_FORWARD_SERVICE_IDLE = 0,
    UART_FORWARD_SERVICE_PROGRESS,
    UART_FORWARD_SERVICE_WAIT_CONFIGURATION,
    UART_FORWARD_SERVICE_BACKPRESSURE,
    UART_FORWARD_SERVICE_DISCONNECTED_RX_DISCARDED,
    UART_FORWARD_SERVICE_USB_RX_LENGTH_FAULT,
    UART_FORWARD_SERVICE_USB_RX_OVERWRITE_FAULT,
    UART_FORWARD_SERVICE_UART_RX_OVERFLOW_FAULT,
    UART_FORWARD_SERVICE_UART_RX_DMA_FAULT,
    UART_FORWARD_SERVICE_UART_TX_DMA_FAULT,
    UART_FORWARD_SERVICE_UART_PARITY_FAULT,
    UART_FORWARD_SERVICE_UART_FRAMING_FAULT,
    UART_FORWARD_SERVICE_UART_NOISE_FAULT,
    UART_FORWARD_SERVICE_UART_OVERRUN_FAULT
} UartForwardServiceResult;

#if UART_FORWARD_ENABLED != 0U
/* GPIO 就绪后启动固定 UART 和 CDC 数据面，清除上次轮询结果。 */
void UartForwardService0_Init(void);
/* 推进 DMA，再分别搬运两个方向；只有目标接收成功才消费源数据。 */
void UartForwardService0_Poll(void);
/* 读取最近一次 Poll 的结果；保留详细故障和断开时丢弃数据的状态供检查。 */
UartForwardServiceResult UartForwardService0_LastResult(void);
#else
/* 关闭转发时 main 仍维持固定服务拓扑；空实现不会引用 CDC、USART 或 DMA。 */
/* 编译关闭时无需初始化任何转发资源。 */
static inline void UartForwardService0_Init(void)
{
}

/* 编译关闭时主循环调用为空，不访问收发硬件。 */
static inline void UartForwardService0_Poll(void)
{
}

/* 编译关闭时固定报告空闲。 */
static inline UartForwardServiceResult UartForwardService0_LastResult(void)
{
    return UART_FORWARD_SERVICE_IDLE;
}
#endif

#endif /* CH32_FT232_UART_FORWARD_SERVICE_H */
