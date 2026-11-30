#include "jtagManager.h"

#define JTAG_RX_PACKET_SIZE (64U)

/* 校验并完整接收一个 1..64 字节包，只写 RX 队列，不解析命令。
 * 参数错误或空间不足时返回对应结果，队列保持原样。
 */
JtagRxPacketResult JTAGManager_RxWritePacket(const JTAGManager *const self,
                                             const uint8_t *const data,
                                             uint16_t length)
{
    const JtagRingBuffer *const rx = self->config->rx;

    if ((length == 0U) || (length > JTAG_RX_PACKET_SIZE))
    {
        return JTAG_RX_PACKET_INVALID_LENGTH;
    }
    if (data == (const uint8_t *)0)
    {
        return JTAG_RX_PACKET_INVALID_DATA;
    }
    if (length > JtagRingBuffer_Free(rx))
    {
        return JTAG_RX_PACKET_BACKPRESSURE;
    }

    /* 收包调度由 USB stream 按 BL702 页头规则负责；跨批次的 MPSSE
     * 相位和 DR32 暂存只属于 manager，满队列不覆盖未执行的字节。
     */
    JtagRingBuffer_Write(rx, data, length);
    return JTAG_RX_PACKET_ACCEPTED;
}

/* 返回当前 RX 批次已收集的字节数，供批次调度和诊断查询。 */
uint16_t JTAGManager_RxUsed(const JTAGManager *const self)
{
    return JtagRingBuffer_Used(self->config->rx);
}

/* 返回 RX 剩余容量，让 USB 在接收下一包前决定是否先交付满批次。 */
uint16_t JTAGManager_RxFree(const JTAGManager *const self)
{
    return JtagRingBuffer_Free(self->config->rx);
}

/* 从 TX 读位置加 offset 起借用连续裸回复，不消费；跨环尾时由 USB 再取第二段。 */
uint16_t JTAGManager_TxPeek(const JTAGManager *const self,
                            uint16_t offset,
                            const uint8_t **const data)
{
    return JtagRingBuffer_Peek(self->config->tx, offset, data);
}

/* USB 完成复制后归还已提交的队首字节；发送忙时不能提前调用以免丢回复。 */
void JTAGManager_TxConsume(const JTAGManager *const self, uint16_t length)
{
    JtagRingBuffer_Consume(self->config->tx, length);
}
