#ifndef CH32_FT232_ST7735S_H
#define CH32_FT232_ST7735S_H

#include <stdint.h>
#include "ch32v20x.h"

#define ST7735S_WIDTH       (160U)
#define ST7735S_HEIGHT      (80U)
/* 缓冲尺寸独立于横屏宽度；仍用原 80×8 像素块，不能随逻辑宽度扩大。 */
#define ST7735S_TILE_WIDTH  (80U)
#define ST7735S_TILE_HEIGHT (8U)
#define ST7735S_LINE_PIXELS (ST7735S_TILE_WIDTH * ST7735S_TILE_HEIGHT)

typedef enum
{
    ST7735S_IDLE = 0,
    ST7735S_DMA_BUSY,
    ST7735S_DMA_FAULT
} ST7735S_Status;

/* 传输状态只由硬件层修改；横屏使用逐行覆盖，不保存竖屏滚动偏移。 */
typedef struct
{
    uint8_t status;
} ST7735S_State;

/* 固定外设和控制脚保存在 Flash；可写状态单独放 RAM，不保留运行期函数表。 */
typedef struct
{
    SPI_TypeDef *const spi;
    DMA_TypeDef *const dma;
    DMA_Channel_TypeDef *const tx_dma;
    volatile uint32_t *const cs_bshr;
    volatile uint32_t *const dc_bshr;
    volatile uint32_t *const rst_bshr;
    const uint32_t cs_mask;
    const uint32_t dc_mask;
    const uint32_t rst_mask;
    ST7735S_State *const state;
} ST7735S;

extern const ST7735S st7735s;
/* 保留旧驱动完整的 80×8 RGB565 图像缓冲；写入前必须等屏幕 DMA 空闲。 */
extern uint16_t line_buffer[ST7735S_LINE_PIXELS];

/* GPIO 就绪后启动 SPI1/DMA3、复位面板并设置 160×80 横屏方向和 RGB565。 */
void ST7735S_Init(const ST7735S *self);
/* 查询并回收 DMA；DMA 完成且 SPI 最后一位移出后才释放 CS 和图像缓冲。 */
ST7735S_Status ST7735S_GetStatus(const ST7735S *self);
/* 等当前图像发送结束；DMA 故障返回 0，避免旧驱动遇错永久卡在 busy 状态。 */
uint8_t ST7735S_WaitIdle(const ST7735S *self);
/* 设置原屏可见区内的写入窗口，坐标含两端；参数由内部绘图代码保证有效。 */
void ST7735S_SetPos(const ST7735S *self, uint16_t x0, uint16_t y0,
                    uint16_t x1, uint16_t y1);
/* 将 RGB565 像素交给 DMA；在 GetStatus 返回空闲前不得改写源图像缓冲。 */
void ST7735S_SendPixels(const ST7735S *self, const uint16_t *pixels, uint16_t count);
/* 按不超过 80×8 的窗口分块填色，坐标含两端，内部调用者保证矩形在屏内。
 * 返回时最后一块可能仍由 DMA 发送，复用图像缓冲前仍须等待空闲。
 */
void ST7735S_FillRect(const ST7735S *self, uint16_t x0, uint16_t y0,
                      uint16_t x1, uint16_t y1, uint16_t color);
/* 用同一块缓冲和多个窗口清屏；启动阶段等待最后一块发送完后才返回。 */
void ST7735S_FillColor(const ST7735S *self, uint16_t color);

/* 面板层使用的普通硬件函数：命令/参数按 8 位发送，像素 DMA 单独用 16 位。 */
void ST7735S_HardwareInit(const ST7735S *self);
void ST7735S_Command(const ST7735S *self, uint8_t command);
void ST7735S_Data(const ST7735S *self, const uint8_t *data, uint16_t count);

#endif /* CH32_FT232_ST7735S_H */
