#ifndef CH32_FT232_UART_DMA_H
#define CH32_FT232_UART_DMA_H

#include <stdint.h>

typedef struct UartDma UartDma;

typedef enum
{
    UART_DMA_FAULT_NONE = 0,
    UART_DMA_FAULT_RX_OVERFLOW,
    UART_DMA_FAULT_RX_DMA,
    UART_DMA_FAULT_TX_DMA,
    UART_DMA_FAULT_PARITY,
    UART_DMA_FAULT_FRAMING,
    UART_DMA_FAULT_NOISE,
    UART_DMA_FAULT_OVERRUN
} UartDmaFault;

typedef enum
{
    UART_DMA_TX_OK = 0,
    UART_DMA_TX_BUSY,
    UART_DMA_TX_INVALID_LENGTH,
    UART_DMA_TX_FAULT
} UartDmaTxResult;

/* 外设、DMA 和状态在编译期静态绑定，具体 USART 由板级配置选择。 */
extern const UartDma UartDma0;

/* 启动循环接收；仅在启动阶段、GPIO 配置完成后调用一次。 */
void UartDma_Init(const UartDma *self);
/* 主循环处理串口错误、通知接收灯钩子、回收发送并启动下一段 TX DMA。 */
void UartDma_Service(const UartDma *self);
/* 查询已锁存的具体故障；不清标志、不重试，故障保留至重新初始化。 */
UartDmaFault UartDma_GetFault(const UartDma *self);
/* 借用 RX 的连续片段；长度为零时检查故障以区分无数据与溢出。 */
uint16_t UartDma_RxPeek(const UartDma *self, const uint8_t **data);
/* 仅在数据已被接收方复制，或明确决定丢弃后消费；长度不得超过借用量。 */
void UartDma_RxConsume(const UartDma *self, uint16_t length);
/* 屏幕启用时提供独立的 RX 读取位置，共用原 DMA 缓冲；USB 忙不会重复显示字节。 */
uint16_t UartDma_RxScreenPeek(const UartDma *self, const uint8_t **data);
/* 仅归还已经复制进屏幕队列的字节，不推进 USB 的读取位置，也不重复触发接收钩子。 */
void UartDma_RxScreenConsume(const UartDma *self, uint16_t length);
/* 查询屏幕这一接收端的故障；USB 消费超时或 UART TX 故障不应阻止屏幕显示。 */
UartDmaFault UartDma_RxScreenGetFault(const UartDma *self);
/* 完整复制到 TX 队列，空间不足时不写入；OK 表示已排队，未必已发到引脚。
 * 上述运行接口均在 Init 完成后的同一主循环中调用。
 */
UartDmaTxResult UartDma_TxWrite(const UartDma *self,
                               const uint8_t *data,
                               uint16_t length);

#endif /* CH32_FT232_UART_DMA_H */
