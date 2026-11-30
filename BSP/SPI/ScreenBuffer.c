#include "ScreenBuffer.h"
#include "displayer.h"
#include "uartDma.h"

struct ScreenBuffer
{
    const UartDma *const uart;
    Displayer *const display;
};

static void screen_buffer_receive(const ScreenBuffer *self);

/* 前景黑、背景白，保留旧项目的屏幕显示风格。 */
static Displayer screen_display = {
    .lcd = &st7735s,
    .foreground = 0x0000U,
    .background = 0xFFFFU
};
const ScreenBuffer ScreenBuffer0 __attribute__((section(".rodata.screen"))) = {
    .uart = &UartDma0,
    .display = &screen_display
};

/* 屏幕复位和清屏有启动延时，先完成它们再开放 UART RX，避免启动期间接收环无人消费。 */
void ScreenBuffer_Init(const ScreenBuffer *const self)
{
    ST7735S_Init(self->display->lcd);
    Displayer_Init(self->display);
}

/* 图像 DMA 完成前不碰图像缓冲；字符仍可进入 128 字节队列，USB 不参与此路径。 */
void ScreenBuffer_Poll(const ScreenBuffer *const self)
{
    if (ST7735S_GetStatus(self->display->lcd) == ST7735S_DMA_FAULT)
    {
        return;
    }
    screen_buffer_receive(self);
    Displayer_Poll(self->display);
}

/* 只使用 UART 提供的借用接口，成功复制进字符环才归还相应字节，不访问 DMA 内部状态。 */
static void screen_buffer_receive(const ScreenBuffer *const self)
{
    const uint8_t *data;
    uint16_t length;
    if (UartDma_RxScreenGetFault(self->uart) != UART_DMA_FAULT_NONE)
    {
        return;
    }
    length = UartDma_RxScreenPeek(self->uart, &data);
    if (length != 0U)
    {
        const uint16_t accepted = Displayer_Enqueue(self->display, data, length);
        UartDma_RxScreenConsume(self->uart, accepted);
    }
}
