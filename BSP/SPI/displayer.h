#ifndef CH32_FT232_DISPLAYER_H
#define CH32_FT232_DISPLAYER_H

#include <stdint.h>
#include "st7735s.h"

#define DISPLAYER_WIDTH_PIXELS  ST7735S_WIDTH
#define DISPLAYER_HEIGHT_PIXELS ST7735S_HEIGHT
#define DISPLAYER_FONT_WIDTH    (8U)
#define DISPLAYER_FONT_HEIGHT   (8U)
#define DISPLAYER_CHAR_PIXELS   (DISPLAYER_FONT_WIDTH * DISPLAYER_FONT_HEIGHT)
#define DISPLAYER_LINE_PIXELS   ST7735S_LINE_PIXELS
#define DISPLAYER_RING_SIZE     (128U)

/* 仅由主循环调用；保留原图像缓冲，字符环留一个空槽区分满/空，实际容量 127。 */
typedef struct
{
    const ST7735S *const lcd;
    const uint16_t foreground;
    const uint16_t background;
    uint16_t cursor_x;
    uint16_t cursor_y;
    uint16_t physical_top_y;
    uint8_t ring[DISPLAYER_RING_SIZE];
    uint16_t read_index;
    uint16_t write_index;
} Displayer;

/* 复位字符队列、光标与滚动位置，按静态绑定的前景/背景色清屏。 */
void Displayer_Init(Displayer *self);
/* 复制显式长度的 UART 字节，接受二进制中的 NUL，不要求字符串结尾。
 * 返回实际入队字节数；队列满时保留 UART 中尚未复制的数据，绝不越界。
 */
uint16_t Displayer_Enqueue(Displayer *self, const uint8_t *data, uint16_t length);
/* DMA 空闲才处理一个字符，避免连续日志一次占满主循环；保留 CR/LF/TAB 和自动换行。 */
void Displayer_Poll(Displayer *self);

#endif /* CH32_FT232_DISPLAYER_H */
