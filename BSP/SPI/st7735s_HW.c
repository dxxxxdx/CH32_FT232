#include "st7735s.h"
#include "ScreenBuffer.h"

#define SCREEN_FLASH __attribute__((section(".rodata.screen")))
/* ST7735S 串行写周期至少 66 ns；当前 PCLK2=144 MHz，除 16 得到 9 MHz。
 * SPI 模式 0、单线只发、软件 NSS；DMA 优先级低于 UART RX，避免挤占接收。
 */
#define SCREEN_SPI_CONFIG ((uint16_t)(SPI_CTLR1_BIDIMODE | SPI_CTLR1_BIDIOE | \
    SPI_CTLR1_MSTR | SPI_CTLR1_SSM | SPI_CTLR1_SSI | SPI_BaudRatePrescaler_16))
#define SCREEN_DMA_CONFIG ((uint32_t)(DMA_CFGR1_DIR | DMA_CFGR1_MINC | \
    DMA_CFGR1_PSIZE_0 | DMA_CFGR1_MSIZE_0))

static void screen_spi_wait_wire(const ST7735S *self);
static uint8_t screen_spi_format(const ST7735S *self, uint16_t format);
static void screen_spi_bytes(const ST7735S *self, const uint8_t *data, uint16_t count);

static ST7735S_State screen_state;
const ST7735S st7735s SCREEN_FLASH = {
    .spi = SPI1,
    .dma = DMA1,
    .tx_dma = DMA1_Channel3,
    .cs_bshr = &SPI_UART_SCREEN_CS_PORT->BSHR,
    .dc_bshr = &SPI_UART_SCREEN_DC_PORT->BSHR,
    .rst_bshr = &SPI_UART_SCREEN_RST_PORT->BSHR,
    .cs_mask = 1UL << SPI_UART_SCREEN_CS_PIN,
    .dc_mask = 1UL << SPI_UART_SCREEN_DC_PIN,
    .rst_mask = 1UL << SPI_UART_SCREEN_RST_PIN,
    .state = &screen_state
};

/* 只启动屏幕独占的 SPI1 和 DMA3；GPIO/重映射由 BoardGpio 统一准备。
 * 不开启 DMA 中断，完成查询由主循环负责，不给 JTAG 增加新的中断入口。
 */
void ST7735S_HardwareInit(const ST7735S *const self)
{
    RCC->APB2PCENR |= RCC_APB2Periph_SPI1;
    RCC->AHBPCENR |= RCC_AHBPeriph_DMA1;
    RCC->APB2PRSTR |= RCC_APB2Periph_SPI1;
    RCC->APB2PRSTR &= ~RCC_APB2Periph_SPI1;
    self->tx_dma->CFGR = 0U;
    self->dma->INTFCR = DMA1_FLAG_GL3;
    self->tx_dma->PADDR = (uint32_t)(uintptr_t)&self->spi->DATAR;
    self->tx_dma->CFGR = SCREEN_DMA_CONFIG;
    self->spi->CTLR2 = SPI_CTLR2_TXDMAEN;
    self->spi->CTLR1 = SCREEN_SPI_CONFIG | SPI_CTLR1_SPE;
    self->state->status = ST7735S_IDLE;
}

/* TC 只表示 DMA 已写入 DATAR；仍须等 TXE 和 BSY，才能释放 CS 与源缓冲。 */
ST7735S_Status ST7735S_GetStatus(const ST7735S *const self)
{
    if (self->state->status == ST7735S_DMA_BUSY)
    {
        const uint32_t flags = self->dma->INTFR;
        if ((flags & DMA1_FLAG_TE3) != 0U)
        {
            self->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
            self->spi->CTLR2 &= (uint16_t)~SPI_CTLR2_TXDMAEN;
            self->spi->CTLR1 &= (uint16_t)~SPI_CTLR1_SPE;
            self->dma->INTFCR = DMA1_FLAG_GL3;
            *self->cs_bshr = self->cs_mask;
            self->state->status = ST7735S_DMA_FAULT;
        }
        else if (((flags & DMA1_FLAG_TC3) != 0U) &&
                 ((self->spi->STATR & (SPI_STATR_TXE | SPI_STATR_BSY)) == SPI_STATR_TXE))
        {
            self->tx_dma->CFGR &= ~(uint32_t)DMA_CFGR1_EN;
            self->dma->INTFCR = DMA1_FLAG_GL3;
            *self->cs_bshr = self->cs_mask;
            self->state->status = ST7735S_IDLE;
        }
    }
    return (ST7735S_Status)self->state->status;
}

/* 只有显式等待才阻塞；错误状态立即退出，主循环可继续运行 USB/UART。 */
uint8_t ST7735S_WaitIdle(const ST7735S *const self)
{
    ST7735S_Status status;
    do
    {
        status = ST7735S_GetStatus(self);
    } while (status == ST7735S_DMA_BUSY);
    return (status == ST7735S_IDLE) ? 1U : 0U;
}

/* 命令始终只发一个 8 位字节，不沿用旧驱动在 16 位模式补 NOP 的发送方式。 */
void ST7735S_Command(const ST7735S *const self, uint8_t command)
{
    if (screen_spi_format(self, 0U) == 0U)
    {
        return;
    }
    *self->dc_bshr = self->dc_mask << 16U;
    *self->cs_bshr = self->cs_mask << 16U;
    screen_spi_bytes(self, &command, 1U);
}

/* 面板参数按高字节在前组织；小数组阻塞发送，返回时 CS 已释放。 */
void ST7735S_Data(const ST7735S *const self, const uint8_t *const data, uint16_t count)
{
    if (screen_spi_format(self, 0U) == 0U)
    {
        return;
    }
    *self->dc_bshr = self->dc_mask;
    *self->cs_bshr = self->cs_mask << 16U;
    screen_spi_bytes(self, data, count);
}

/* 像素切到 16 位 MSB first，DMA 以 halfword 读取，线上自然成为 RGB565 高字节在前。 */
void ST7735S_SendPixels(const ST7735S *const self,
                        const uint16_t *const pixels, uint16_t count)
{
    if (screen_spi_format(self, SPI_CTLR1_DFF) == 0U)
    {
        return;
    }
    self->tx_dma->MADDR = (uint32_t)(uintptr_t)pixels;
    self->tx_dma->CNTR = count;
    self->dma->INTFCR = DMA1_FLAG_GL3;
    *self->dc_bshr = self->dc_mask;
    *self->cs_bshr = self->cs_mask << 16U;
    self->state->status = ST7735S_DMA_BUSY;
    __asm volatile ("fence iorw, iorw" ::: "memory");
    self->tx_dma->CFGR |= DMA_CFGR1_EN;
}

/* TXE 不是线空闲，释放片选与切换字宽都必须同时等待 BSY 清零。 */
static void screen_spi_wait_wire(const ST7735S *const self)
{
    while ((self->spi->STATR & SPI_STATR_TXE) == 0U) {}
    while ((self->spi->STATR & SPI_STATR_BSY) != 0U) {}
}

/* 等前一笔 DMA 结束后才能关 SPE 改 DFF；已锁存的错误不自动清除或重试。 */
static uint8_t screen_spi_format(const ST7735S *const self, uint16_t format)
{
    if (ST7735S_WaitIdle(self) == 0U)
    {
        return 0U;
    }
    if ((self->spi->CTLR1 & SPI_CTLR1_DFF) != format)
    {
        screen_spi_wait_wire(self);
        self->spi->CTLR1 &= (uint16_t)~SPI_CTLR1_SPE;
        self->spi->CTLR1 = (uint16_t)((self->spi->CTLR1 & ~SPI_CTLR1_DFF) | format);
        self->spi->CTLR1 |= SPI_CTLR1_SPE;
    }
    return 1U;
}

/* 只用于短命令/参数；显式 byte MMIO 避免小端 halfword 改变参数顺序。 */
static void screen_spi_bytes(const ST7735S *const self,
                             const uint8_t *const data, uint16_t count)
{
    for (uint16_t i = 0U; i < count; i++)
    {
        while ((self->spi->STATR & SPI_STATR_TXE) == 0U) {}
        *(volatile uint8_t *)&self->spi->DATAR = data[i];
    }
    screen_spi_wait_wire(self);
    *self->cs_bshr = self->cs_mask;
}
