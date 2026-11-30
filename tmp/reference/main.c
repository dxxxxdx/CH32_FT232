#include "ch32x035.h"
#include "BSP/BSP.h"
#include "dev/st7735s.h"
#include "dev/displayer.h"
#include "WCH_USBCDC/UART.h"


#define LCD_LINE_PIXELS        (80U * 8U)

uint16_t line_buffer[LCD_LINE_PIXELS] __attribute__((aligned(4)));
Displayer display;


static void LCD_DMA_IRQ_Init(void)
{
    NVIC_InitTypeDef nvic = {0};

    DMA_ClearITPendingBit(DMA1_IT_GL3);
    DMA_ITConfig(DMA1_Channel3, DMA_IT_TC | DMA_IT_TE, ENABLE);

    nvic.NVIC_IRQChannel = DMA1_Channel3_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 0;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}


int main(void)
{
    Delay_Init();
    BSP_GPIO_InitAll();
    BSP_SPI_Init();
    BSP_DMA_Tx_Init(
        DMA1_Channel3,
        (u32)&SPI1->DATAR,
        (u32)line_buffer,
        LCD_LINE_PIXELS
    );
    LCD_DMA_IRQ_Init();

    ST7735S_Init(&st7735s);
    Displayer_Init(&display, &st7735s, 0x0000U, 0xFFFFU);
    Displayer_Clear(&display);

    RCC_Configuration();
    TIM3_Init();
    UART2_Init(1, DEF_UARTx_BAUDRATE, DEF_UARTx_STOPBIT, DEF_UARTx_PARITY);
    USBFS_RCC_Init();
    USBFS_Device_Init(ENABLE, PWR_VDD_3V3);

    while(1)
    {
        UART2_DataTx_Deal();
        UART2_DataRx_Deal();
        Displayer_Poll(&display);
    }
}
