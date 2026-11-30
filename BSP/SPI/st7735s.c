#include "st7735s.h"
#include "debug.h"

/* 原模组可见区偏移为 (26,1)，MADCTL.MV 交换行列后使用 (1,26)。
 * 逻辑尺寸为 160×80，控制器原生 GRAM 不随旋转改变。
 */
#define SCREEN_X_OFFSET (1U)
#define SCREEN_Y_OFFSET (26U)
/* ST7735S 手册 10.1.29：MY(bit7)+MV(bit5)，相对 0x60 横屏翻转 180°，RGB 顺序不变。 */
#define SCREEN_MADCTL_LANDSCAPE (0xA0U)

static void screen_reset_panel(const ST7735S *self);

/* 启动阶段使用 Delay_Ms，此时自由运行时基尚未启动，也尚未开启 UART 接收。 */
void ST7735S_Init(const ST7735S *const self)
{
    ST7735S_HardwareInit(self);
    screen_reset_panel(self);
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

/* 一次填满原 640 像素缓冲，随后只读复用它；新窗口发命令前会等待前一块完成。
 * 160×8 字符行拆成两个 80×8 窗口，矩形边缘不足一块时按实际像素数发送。
 */
void ST7735S_FillRect(const ST7735S *const self, uint16_t x0, uint16_t y0,
                      uint16_t x1, uint16_t y1, uint16_t color)
{
    if (ST7735S_WaitIdle(self) == 0U)
    {
        return;
    }
    for (uint16_t i = 0U; i < ST7735S_LINE_PIXELS; i++)
    {
        line_buffer[i] = color;
    }
    for (uint16_t y = y0; y <= y1; y += ST7735S_TILE_HEIGHT)
    {
        const uint16_t remaining_height = y1 - y + 1U;
        const uint16_t height = (remaining_height < ST7735S_TILE_HEIGHT)
                                    ? remaining_height : ST7735S_TILE_HEIGHT;
        for (uint16_t x = x0; x <= x1; x += ST7735S_TILE_WIDTH)
        {
            const uint16_t remaining_width = x1 - x + 1U;
            const uint16_t width = (remaining_width < ST7735S_TILE_WIDTH)
                                       ? remaining_width : ST7735S_TILE_WIDTH;
            ST7735S_SetPos(self, x, y, x + width - 1U, y + height - 1U);
            ST7735S_SendPixels(self, line_buffer, width * height);
        }
    }
}

/* 整屏共 20 个 80×8 窗口；不分配整屏缓存，初始化返回前确认最后一块也已结束。 */
void ST7735S_FillColor(const ST7735S *const self, uint16_t color)
{
    ST7735S_FillRect(self, 0U, 0U, ST7735S_WIDTH - 1U, ST7735S_HEIGHT - 1U, color);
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
    const uint8_t orientation = SCREEN_MADCTL_LANDSCAPE;
    ST7735S_Command(self, 0x36U);
    ST7735S_Data(self, &orientation, 1U);
    /* 硬复位已将 VSCSAD 恢复为 0；横屏不设置竖屏的 0x33/0x37 滚动区。 */
    ST7735S_Command(self, 0x13U); /* NORON。 */
    ST7735S_Command(self, 0x29U); /* DISPON。 */
    Delay_Ms(20U);
}
