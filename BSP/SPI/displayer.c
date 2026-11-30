#include "displayer.h"
#include "ascii_font.h"

#define DISPLAYER_RING_MASK (DISPLAYER_RING_SIZE - 1U)

static uint16_t displayer_physical_y(const Displayer *self);
static void displayer_clear_line(Displayer *self);
static void displayer_render_char(Displayer *self, uint8_t c);
static void displayer_new_line(Displayer *self);
static void displayer_draw_char(Displayer *self, uint8_t c);
static void displayer_process_char(Displayer *self, uint8_t c);

/* 图像缓冲只留原来的这一份，640 个 RGB565 像素共 1280 字节。 */
uint16_t line_buffer[ST7735S_LINE_PIXELS] __attribute__((aligned(4)));

/* 配置在对象静态定义时绑定，初始化只复位运行状态并清屏。 */
void Displayer_Init(Displayer *const self)
{
    self->cursor_x = 0U;
    self->cursor_y = 0U;
    self->physical_top_y = 0U;
    self->read_index = 0U;
    self->write_index = 0U;
    ST7735S_FillColor(self->lcd, self->background);
}

/* 按可用空间复制字节；不把 UART 数据当 C 字符串，NUL 也会正常归还源位置。 */
uint16_t Displayer_Enqueue(Displayer *const self,
                           const uint8_t *const data, uint16_t length)
{
    uint16_t accepted = 0U;
    while (accepted < length)
    {
        const uint16_t next = (self->write_index + 1U) & DISPLAYER_RING_MASK;
        if (next == self->read_index)
        {
            break;
        }
        self->ring[self->write_index] = data[accepted++];
        self->write_index = next;
    }
    return accepted;
}

/* 每轮至多取一个字符；DMA 未完成时不出队，也不改写共用图像缓冲。 */
void Displayer_Poll(Displayer *const self)
{
    if ((ST7735S_GetStatus(self->lcd) != ST7735S_IDLE) ||
        (self->read_index == self->write_index))
    {
        return;
    }
    const uint8_t c = self->ring[self->read_index];
    self->read_index = (self->read_index + 1U) & DISPLAYER_RING_MASK;
    displayer_process_char(self, c);
}

/* 屏幕滚动后，逻辑行映射到循环 GRAM；8 像素对齐使单行窗口始终不跨环尾。 */
static uint16_t displayer_physical_y(const Displayer *const self)
{
    const uint16_t y = self->physical_top_y + self->cursor_y;
    return (y >= DISPLAYER_HEIGHT_PIXELS) ? y - DISPLAYER_HEIGHT_PIXELS : y;
}

/* 写背景前等前一笔 DMA 归还缓冲，解决旧驱动先覆盖像素、后等待发送的竞争。 */
static void displayer_clear_line(Displayer *const self)
{
    const uint16_t y = displayer_physical_y(self);
    if (ST7735S_WaitIdle(self->lcd) == 0U)
    {
        return;
    }
    for (uint16_t i = 0U; i < DISPLAYER_LINE_PIXELS; i++)
    {
        line_buffer[i] = self->background;
    }
    ST7735S_SetPos(self->lcd, 0U, y, DISPLAYER_WIDTH_PIXELS - 1U,
                    y + DISPLAYER_FONT_HEIGHT - 1U);
    ST7735S_SendPixels(self->lcd, line_buffer, DISPLAYER_LINE_PIXELS);
}

/* 原 5×7 字形仍画在 8×8 单元中；像素直接写原行缓冲，不另加字形缓存。 */
static void displayer_render_char(Displayer *const self, uint8_t c)
{
    const uint8_t *const glyph = AsciiFont_GetGlyph(c);
    const uint16_t y = displayer_physical_y(self);
    uint16_t out = 0U;

    if (ST7735S_WaitIdle(self->lcd) == 0U)
    {
        return;
    }
    for (uint8_t py = 0U; py < DISPLAYER_FONT_HEIGHT; py++)
    {
        const uint8_t bits = (py < 7U) ? glyph[py] : 0U;
        for (uint8_t px = 0U; px < DISPLAYER_FONT_WIDTH; px++)
        {
            const uint8_t on = ((px >= 1U) && (px <= 5U))
                                   ? (bits >> (5U - px)) & 1U : 0U;
            line_buffer[out++] = (on != 0U) ? self->foreground : self->background;
        }
    }
    ST7735S_SetPos(self->lcd, self->cursor_x, y,
                    self->cursor_x + DISPLAYER_FONT_WIDTH - 1U,
                    y + DISPLAYER_FONT_HEIGHT - 1U);
    ST7735S_SendPixels(self->lcd, line_buffer, DISPLAYER_CHAR_PIXELS);
}

/* 普通换行只移动光标；到屏底时滚动 GRAM，再清除刚露出的底行。 */
static void displayer_new_line(Displayer *const self)
{
    self->cursor_x = 0U;
    if ((self->cursor_y + DISPLAYER_FONT_HEIGHT) < DISPLAYER_HEIGHT_PIXELS)
    {
        self->cursor_y += DISPLAYER_FONT_HEIGHT;
    }
    else
    {
        const uint16_t exposed = ST7735S_Scroll8(self->lcd);
        self->physical_top_y = exposed + DISPLAYER_FONT_HEIGHT;
        if (self->physical_top_y >= DISPLAYER_HEIGHT_PIXELS)
        {
            self->physical_top_y -= DISPLAYER_HEIGHT_PIXELS;
        }
    }
    displayer_clear_line(self);
}

/* 可打印字符在右边界自动换行；此函数也供 TAB 展开使用，避免原驱动的递归调用。 */
static void displayer_draw_char(Displayer *const self, uint8_t c)
{
    if (self->cursor_x >= DISPLAYER_WIDTH_PIXELS)
    {
        displayer_new_line(self);
    }
    displayer_render_char(self, c);
    self->cursor_x += DISPLAYER_FONT_WIDTH;
}

/* 沿用日志语义：CR 回行首，LF 换行，TAB 到下一个 4 字符边界，非 ASCII 显示问号。 */
static void displayer_process_char(Displayer *const self, uint8_t c)
{
    switch (c)
    {
    case '\0':
        return;
    case '\r':
        self->cursor_x = 0U;
        return;
    case '\n':
        displayer_new_line(self);
        return;
    case '\t':
        do
        {
            displayer_draw_char(self, ' ');
        } while (((self->cursor_x / DISPLAYER_FONT_WIDTH) & 3U) != 0U);
        return;
    default:
        if ((c < 0x20U) || (c > 0x7EU))
        {
            c = '?';
        }
        displayer_draw_char(self, c);
        return;
    }
}

_Static_assert(DISPLAYER_RING_SIZE == 128U, "screen byte queue must stay at 128 bytes");
_Static_assert((DISPLAYER_RING_SIZE & DISPLAYER_RING_MASK) == 0U,
               "screen byte queue must be a power of two");
_Static_assert(sizeof(line_buffer) == 1280U, "keep the original complete image buffer");
