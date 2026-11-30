#include "st7735s.h"
#include "debug.h"

/* 沿用原 80×160 模组的窗口和 MY/MX 扫描方向，不能套用其它 ST7735 屏偏移。 */
#define SCREEN_X_OFFSET    (26U)
#define SCREEN_Y_OFFSET    (1U)
#define SCREEN_GRAM_HEIGHT (162U)
#define SCREEN_SCROLL_STEP (8U)
#define SCREEN_SCROLL_WRAP (ST7735S_HEIGHT - SCREEN_SCROLL_STEP)

static void screen_reset_panel(const ST7735S *self);
static void screen_init_scroll(const ST7735S *self);
static void screen_set_scroll(const ST7735S *self, uint16_t offset);

/* 启动阶段使用 Delay_Ms，此时自由运行时基尚未启动，也尚未开启 UART 接收。 */
void ST7735S_Init(const ST7735S *const self)
{
    ST7735S_HardwareInit(self);
    screen_reset_panel(self);
    screen_init_scroll(self);
}

/* CASET/RASET 的参数是大端字节序；每条命令保持真正的 8 位 SPI 帧。 */
void ST7735S_SetPos(const ST7735S *const self, uint16_t x0, uint16_t y0,
                    uint16_t x1, uint16_t y1)
{
    const uint16_t ax0 = x0 + SCREEN_X_OFFSET;
    const uint16_t ax1 = x1 + SCREEN_X_OFFSET;
    const uint16_t ay0 = y0 + SCREEN_Y_OFFSET;
    const uint16_t ay1 = y1 + SCREEN_Y_OFFSET;
    uint8_t args[4];

    ST7735S_Command(self, 0x2AU); /* CASET：列窗口。 */
    args[0] = (uint8_t)(ax0 >> 8U);
    args[1] = (uint8_t)ax0;
    args[2] = (uint8_t)(ax1 >> 8U);
    args[3] = (uint8_t)ax1;
    ST7735S_Data(self, args, 4U);
    ST7735S_Command(self, 0x2BU); /* RASET：行窗口。 */
    args[0] = (uint8_t)(ay0 >> 8U);
    args[1] = (uint8_t)ay0;
    args[2] = (uint8_t)(ay1 >> 8U);
    args[3] = (uint8_t)ay1;
    ST7735S_Data(self, args, 4U);
    ST7735S_Command(self, 0x2CU); /* RAMWR：后续像素写入当前窗口。 */
}

/* MY 反转后，VSCSAD 减 8 才是视觉上滚；返回新底行用于复用旧顶行的 GRAM。 */
uint16_t ST7735S_Scroll8(const ST7735S *const self)
{
    const uint16_t previous = self->state->scroll_offset;
    const uint16_t next = (previous >= SCREEN_SCROLL_STEP)
                              ? previous - SCREEN_SCROLL_STEP
                              : previous + SCREEN_SCROLL_WRAP;
    const uint16_t top = (next == 0U) ? 0U : ST7735S_HEIGHT - next;
    uint16_t exposed = top + SCREEN_SCROLL_WRAP;

    screen_set_scroll(self, next);
    if (exposed >= ST7735S_HEIGHT)
    {
        exposed -= ST7735S_HEIGHT;
    }
    return exposed;
}

/* 共用旧驱动完整的 640 像素行缓冲；先等 DMA 释放它，再填充和分块清屏。 */
void ST7735S_FillColor(const ST7735S *const self, uint16_t color)
{
    if (ST7735S_WaitIdle(self) == 0U)
    {
        return;
    }
    for (uint16_t i = 0U; i < ST7735S_LINE_PIXELS; i++)
    {
        line_buffer[i] = color;
    }
    screen_set_scroll(self, 0U);
    ST7735S_SetPos(self, 0U, 0U, ST7735S_WIDTH - 1U, ST7735S_HEIGHT - 1U);
    for (uint8_t block = 0U; block < ST7735S_HEIGHT / SCREEN_SCROLL_STEP; block++)
    {
        ST7735S_SendPixels(self, line_buffer, ST7735S_LINE_PIXELS);
    }
    (void)ST7735S_WaitIdle(self);
}

/* 先硬复位，再 Sleep Out；使用毫秒时基代替旧项目依赖 CPU 频率的空循环。 */
static void screen_reset_panel(const ST7735S *const self)
{
    *self->cs_bshr = self->cs_mask;
    *self->dc_bshr = self->dc_mask;
    *self->rst_bshr = self->rst_mask << 16U;
    Delay_Ms(10U);
    *self->rst_bshr = self->rst_mask;
    Delay_Ms(120U);
    ST7735S_Command(self, 0x11U); /* SLPOUT。 */
    Delay_Ms(120U);
    const uint8_t pixel_format = 0x05U; /* COLMOD：RGB565。 */
    ST7735S_Command(self, 0x3AU);
    ST7735S_Data(self, &pixel_format, 1U);
    const uint8_t orientation = 0xC0U; /* MADCTL：MY/MX，RGB 顺序，与原屏一致。 */
    ST7735S_Command(self, 0x36U);
    ST7735S_Data(self, &orientation, 1U);
    ST7735S_Command(self, 0x13U); /* NORON。 */
    ST7735S_Command(self, 0x29U); /* DISPON。 */
    Delay_Ms(20U);
}

/* 162 行 GRAM 中，上下各固定 1 行，中间 160 行参与硬件滚动。 */
static void screen_init_scroll(const ST7735S *const self)
{
    const uint8_t args[6] = {
        0U, SCREEN_Y_OFFSET,
        0U, ST7735S_HEIGHT,
        0U, SCREEN_GRAM_HEIGHT - SCREEN_Y_OFFSET - ST7735S_HEIGHT
    };
    ST7735S_Command(self, 0x33U); /* VSCRDEF。 */
    ST7735S_Data(self, args, 6U);
    screen_set_scroll(self, 0U);
}

/* 只有面板层保存硬件滚动偏移，显示层保存逻辑光标，不重复推算总滚动次数。 */
static void screen_set_scroll(const ST7735S *const self, uint16_t offset)
{
    const uint16_t address = SCREEN_Y_OFFSET + offset;
    const uint8_t args[2] = {(uint8_t)(address >> 8U), (uint8_t)address};
    ST7735S_Command(self, 0x37U); /* VSCSAD。 */
    ST7735S_Data(self, args, 2U);
    self->state->scroll_offset = offset;
}
