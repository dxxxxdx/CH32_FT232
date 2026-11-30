#include "jtagRingBuffer.h"

_Static_assert(sizeof(JtagRingBufferState) <= 6U,
               "JTAG ring buffer exceeds its static RAM budget");

/* 丢弃队列中的全部数据并将读写位置归零；只清索引，不擦除底层数组。 */
void JtagRingBuffer_Clear(const JtagRingBuffer *const self)
{
    /* used 清零即归还整个静态队列，旧字节不可见，不浪费启动时间擦数组。 */
    self->state->read_pos = 0U;
    self->state->write_pos = 0U;
    self->state->used = 0U;
}

/* 返回尚未消费的字节数，供解析器确定本批输入量和 USB 查询队列占用。 */
uint16_t JtagRingBuffer_Used(const JtagRingBuffer *const self)
{
    return self->state->used;
}

/* 返回还能写入的字节数；调用方必须先检查空间，再执行 Put 或 Write。 */
uint16_t JtagRingBuffer_Free(const JtagRingBuffer *const self)
{
    return (uint16_t)(self->mask + 1U - self->state->used);
}

/* 查看队首字节但不消费；调用方必须保证队列非空。 */
uint8_t JtagRingBuffer_Front(const JtagRingBuffer *const self)
{
    return self->data[self->state->read_pos];
}

/* 取出并消费队首一个字节，读位置到末尾后回卷；调用方保证队列非空。 */
uint8_t JtagRingBuffer_Take(const JtagRingBuffer *const self)
{
    const uint8_t value = self->data[self->state->read_pos];

    self->state->read_pos =
        (uint16_t)((self->state->read_pos + 1U) & self->mask);
    self->state->used--;
    return value;
}

/* 向队尾追加一个字节并更新占用量；调用方保证至少有一个空位。 */
void JtagRingBuffer_Put(const JtagRingBuffer *const self, uint8_t value)
{
    self->data[self->state->write_pos] = value;
    self->state->write_pos =
        (uint16_t)((self->state->write_pos + 1U) & self->mask);
    self->state->used++;
}

/* 完整复制一段数据到队尾，允许跨环尾；调用方保证空间足够，不做部分写入。 */
void JtagRingBuffer_Write(const JtagRingBuffer *const self,
                            const uint8_t *const data,
                            uint16_t length)
{
    for (uint16_t index = 0U; index < length; index++)
    {
        JtagRingBuffer_Put(self, data[index]);
    }
}

/* 借用从读位置加 offset 起的连续片段，不移动索引，长度截到环尾。
 * offset 超出已有数据时返回 0 并清空输出指针；跨环尾的数据需再次借用。
 */
uint16_t JtagRingBuffer_Peek(const JtagRingBuffer *const self,
                               uint16_t offset,
                               const uint8_t **const data)
{
    uint16_t contiguous;
    uint16_t position;

    if (offset >= self->state->used)
    {
        *data = (const uint8_t *)0;
        return 0U;
    }

    position = (uint16_t)((self->state->read_pos + offset) & self->mask);
    contiguous = (uint16_t)(self->mask + 1U - position);
    if (contiguous > self->state->used - offset)
    {
        contiguous = (uint16_t)(self->state->used - offset);
    }
    *data = &self->data[position];
    return contiguous;
}

/* 归还队首 length 个字节，不复制或擦除内容；调用方保证长度不超过占用量，
 * 且借用这些字节的发送方已完成复制或传输，允许后续写入复用空间。
 */
void JtagRingBuffer_Consume(const JtagRingBuffer *const self, uint16_t length)
{
    /* length 来自从读位置连续借用的一至两段，由上层维持不越界契约。 */
    self->state->read_pos =
        (uint16_t)((self->state->read_pos + length) & self->mask);
    self->state->used = (uint16_t)(self->state->used - length);
}
