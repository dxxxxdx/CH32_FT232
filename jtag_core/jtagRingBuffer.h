#ifndef CH32_FT232_JTAG_RING_BUFFER_H
#define CH32_FT232_JTAG_RING_BUFFER_H

#include <stdint.h>

#define JTAG_RING_BUFFER_FLASH __attribute__((section(".rodata.jtag_rb")))

typedef struct JtagRingBuffer JtagRingBuffer;

typedef struct
{
    uint16_t read_pos;
    uint16_t write_pos;
    uint16_t used;
} JtagRingBufferState;

struct JtagRingBuffer
{
    JtagRingBufferState *const state;
    uint8_t *const data;
    const uint16_t mask;
};

/* 队列实现固定；索引只由这些普通函数维护，调用方不直接修改状态。
 * 接口不加锁，调用方串行访问，并在读写前保证数据量或空闲容量满足要求。
 */
void JtagRingBuffer_Clear(const JtagRingBuffer *self);
uint16_t JtagRingBuffer_Used(const JtagRingBuffer *self);
uint16_t JtagRingBuffer_Free(const JtagRingBuffer *self);
uint8_t JtagRingBuffer_Front(const JtagRingBuffer *self);
uint8_t JtagRingBuffer_Take(const JtagRingBuffer *self);
void JtagRingBuffer_Put(const JtagRingBuffer *self, uint8_t value);
void JtagRingBuffer_Write(const JtagRingBuffer *self,
                          const uint8_t *data,
                          uint16_t length);
uint16_t JtagRingBuffer_Peek(const JtagRingBuffer *self,
                             uint16_t offset,
                             const uint8_t **data);
void JtagRingBuffer_Consume(const JtagRingBuffer *self, uint16_t length);

#define JTAG_RING_BUFFER_DEFINE(name, size)                                \
    _Static_assert((size) >= 2U && (size) <= 32768U &&                     \
                   (((size) & ((size) - 1U)) == 0U),                      \
                   "JTAG ring capacity must be a bounded power of two"); \
    static uint8_t name##_data[size];                                     \
    static JtagRingBufferState name##_state;                               \
    static const JtagRingBuffer name JTAG_RING_BUFFER_FLASH = {            \
        .state = &name##_state,                                             \
        .data = name##_data,                                                \
        .mask = (size) - 1U                                                 \
    }

#endif /* CH32_FT232_JTAG_RING_BUFFER_H */
