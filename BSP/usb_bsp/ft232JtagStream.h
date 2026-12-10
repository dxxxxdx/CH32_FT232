#ifndef CH32_FT232_JTAG_STREAM_H
#define CH32_FT232_JTAG_STREAM_H

#include "ft232Usbd.h"
#include "jtagManager.h"

typedef struct Ft232JtagStreamState Ft232JtagStreamState;

typedef struct
{
    const Ft232Usbd *const usb;
    Ft232JtagStreamState *const state;
} Ft232JtagStream;

typedef enum
{
    FT232_JTAG_RX_IDLE = 0,    /* 本轮无新增数据，仍可能处于收集等待中。 */
    FT232_JTAG_RX_PROGRESS,    /* 已入队一个包，继续等待当前批次结束。 */
    FT232_JTAG_RX_READY,       /* 数据已入队，本批可以交给解析器执行。 */
    FT232_JTAG_RX_BATCH_FULL   /* 旧批次已满，当前触发包尚未入队。 */
} Ft232JtagRxResult;

typedef enum
{
    FT232_JTAG_TX_IDLE = 0,
    FT232_JTAG_TX_PROGRESS,
    FT232_JTAG_TX_WAIT
} Ft232JtagTxResult;

extern const Ft232JtagStream Ft232JtagStream0;

/* 初始化收集相位并开启 JTAG OUT；在解析器和 GPIO 就绪后调用。 */
void Ft232JtagStream_Init(const Ft232JtagStream *self);
/* 放弃旧收集相位、归还 OUT 邮箱；不负责清除解析器或队列。 */
void Ft232JtagStream_Reset(const Ft232JtagStream *self);

/* USB 层只借用 manager 的队列接口，不调用解析器。Receive 负责收包、
 * 批次收集和入队；短包、ZLP、满批或末包后空闲 2 ms 时交付。
 * 返回 READY/BATCH_FULL 后由外层执行整批解析。
 * 所有调用保持在同一主循环临界区，USB ISR 只发布邮箱与事件。
 */
Ft232JtagRxResult Ft232JtagStream_Receive(const Ft232JtagStream *self,
                                          const JTAGManager *jtag);

/* 解析成功后归还批次。满批触发包留给下一轮，其余最后一包此时才释放。 */
void Ft232JtagStream_BatchComplete(const Ft232JtagStream *self,
                                   Ft232JtagRxResult rx_result);

/* 收集期间禁止新 IN；其余时间从 TX 队列借用至多两段，复制成功才消费。 */
Ft232JtagTxResult Ft232JtagStream_Transmit(const Ft232JtagStream *self,
                                           const JTAGManager *jtag);

#endif /* CH32_FT232_JTAG_STREAM_H */
