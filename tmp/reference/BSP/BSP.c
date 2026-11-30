#include "ch32x035.h"
#include "ch32x035_rcc.h"
#include "BSP/BSP.h"
/*
 * GPIO 配置字段，每个引脚占 4 bit：
 *
 * 0x0：模拟输入
 * 0x1：通用推挽输出，10 MHz
 * 0x4：浮空输入
 * 0x8：上拉/下拉输入，由 OUTDR 决定方向
 * 0x9：复用推挽输出，10 MHz
 * 0xB：复用推挽输出，50 MHz
 */

/*
 * PA0/PA1 待定配置。
 *
 * 高半字节对应 PA1，低半字节对应 PA0。
 * 默认 0x44：两个引脚均保持复位态浮空输入。
 *
 * 如果以后都改为上拉输入：
 *
 * #define BSP_PA01_CFG_NIBBLES  0x88U
 * #define BSP_PA01_SET_MASK     0x00000003U
 */
#ifndef BSP_PA01_CFG_NIBBLES
#define BSP_PA01_CFG_NIBBLES    0x44U
#endif

#ifndef BSP_PA01_SET_MASK
#define BSP_PA01_SET_MASK       0x00000000U
#endif

#ifndef BSP_PA01_RESET_MASK
#define BSP_PA01_RESET_MASK     0x00000000U
#endif

/*
 * PC14/PC15 待定配置。
 *
 * 高半字节对应 PC15，低半字节对应 PC14。
 * 默认 0x44：两个引脚均保持复位态浮空输入。
 *
 * 如果以后都改为上拉输入：
 *
 * #define BSP_PC1415_CFG_NIBBLES  0x88U
 * #define BSP_PC1415_SET_MASK     0x0000C000U
 */
#ifndef BSP_PC1415_CFG_NIBBLES
#define BSP_PC1415_CFG_NIBBLES    0x44U
#endif

#ifndef BSP_PC1415_SET_MASK
#define BSP_PC1415_SET_MASK       0x00000000U
#endif

#ifndef BSP_PC1415_RESET_MASK
#define BSP_PC1415_RESET_MASK     0x00000000U
#endif


void BSP_GPIO_InitAll(void)
{
    const uint32_t gpioa_cfglr =
        0x91918900U |
        (BSP_PA01_CFG_NIBBLES & 0xFFU);

    const uint32_t gpioa_cfghr = 0x88888888U;
    const uint32_t gpioa_cfgxr = 0x88888888U;

    const uint32_t gpiob_cfglr = 0x88888811U;
    const uint32_t gpiob_cfghr = 0x88818888U;
    const uint32_t gpiob_cfgxr = 0x88888888U;

    const uint32_t gpioc_cfglr = 0x88888888U;

    const uint32_t gpioc_cfghr =
        0x00884488U |
        ((BSP_PC1415_CFG_NIBBLES & 0xFFU) << 24U);

    RCC_APB2PeriphClockCmd(
        RCC_APB2Periph_GPIOA |
        RCC_APB2Periph_GPIOB |
        RCC_APB2Periph_GPIOC |
        RCC_APB2Periph_AFIO,
        ENABLE
    );

    /*
     * 先写 OUTDR，再切换引脚模式，避免输出瞬间出现错误电平。
     *
     * PA2  MCU_TX  = 1，UART 空闲态
     * PA3  MCU_RX  = 1，选择输入上拉
     * PA4  SCR_CS  = 1，屏幕不选中
     * PA5  SCR_SCK = 0，SPI Mode 0 空闲态
     * PA7  SCR_SDA = 0
     *
     * PA8..PA23 是 F8U6 未引出引脚，全部选择上拉。
     */
    GPIOA->BSHR =
        0x0000FF1CU |
        (BSP_PA01_SET_MASK & 0x00000003U);

    GPIOA->BCR =
        0x000000A0U |
        (BSP_PA01_RESET_MASK & 0x00000003U);

    GPIOA->BSXR = 0x000000FFU;

    /*
     * PB0  SCR_RST = 1，解除复位
     * PB1  SCR_DC  = 0，默认命令模式
     * PB3  SW      = 1，上拉输入
     * PB11 SW      = 1，上拉输入
     * PB12 LED     = 0，默认熄灭
     *
     * 其余 F8U6 未引出的 PB 引脚全部选择上拉。
     */
    GPIOB->BSHR = 0x0000EFFDU;
    GPIOB->BCR  = 0x00001002U;
    GPIOB->BSXR = 0x000000FFU;

    /*
     * PC0..PC9、PC12、PC13、PC20 是 F8U6 未引出引脚。
     *
     * PC14/PC15 由上方宏决定。
     * PC16/PC17 是 USB。
     * PC18/PC19 是 SDI 调试口。
     */
    GPIOC->BSHR =
        0x000033FFU |
        (BSP_PC1415_SET_MASK & 0x0000C000U);

    GPIOC->BCR =
        BSP_PC1415_RESET_MASK & 0x0000C000U;

    /* PC20 对应扩展置位寄存器的 bit4。 */
    GPIOC->BSXR = 0x00000010U;

    /*
     * GPIOA：
     *
     * PA0  宏配置，默认浮空输入
     * PA1  宏配置，默认浮空输入
     * PA2  USART2_TX，复用推挽 10 MHz
     * PA3  USART2_RX，上拉输入
     * PA4  SCR_CS，通用推挽 10 MHz
     * PA5  SPI1_SCK，复用推挽 10 MHz
     * PA6  SPI1_MISO，浮空输入；板上已经接地
     * PA7  SPI1_MOSI，复用推挽 10 MHz
     * PA8..PA23 未引出，上拉输入
     */
    GPIOA->CFGLR = gpioa_cfglr;
    GPIOA->CFGHR = gpioa_cfghr;
    GPIOA->CFGXR = gpioa_cfgxr;

    /*
     * GPIOB：
     *
     * PB0  SCR_RST，通用推挽 10 MHz
     * PB1  SCR_DC，通用推挽 10 MHz
     * PB3  SW，上拉输入
     * PB11 SW，上拉输入
     * PB12 LED，通用推挽 10 MHz
     *
     * 其余均为该封装未引出的引脚，上拉输入。
     */
    GPIOB->CFGLR = gpiob_cfglr;
    GPIOB->CFGHR = gpiob_cfghr;
    GPIOB->CFGXR = gpiob_cfgxr;

    /*
     * GPIOC：
     *
     * PC14/PC15 由宏配置
     * PC16/PC17 保持 USB 默认状态
     * PC18/PC19 保持 SDI 调试状态
     */
    GPIOC->CFGLR = gpioc_cfglr;
    GPIOC->CFGHR = gpioc_cfghr;

    /*
     * CFGXR 只修改 PC20，严格保留 PC16..PC19。
     * PC21..PC23 同样不碰。
     */
    GPIOC->CFGXR =
        (GPIOC->CFGXR & ~0x000F0000U) |
        0x00080000U;

    __asm volatile("fence iorw, iorw" ::: "memory");
}



void BSP_SPI_Init(void)
{

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1, ENABLE);


    SPI_Cmd(SPI1, DISABLE);


    SPI_InitTypeDef  SPI_InitStructure = {0};
    SPI_InitStructure.SPI_Direction = SPI_Direction_1Line_Tx;
    SPI_InitStructure.SPI_Mode = SPI_Mode_Master;
    SPI_InitStructure.SPI_DataSize = SPI_DataSize_8b;
    SPI_InitStructure.SPI_CPOL = SPI_CPOL_Low;
    SPI_InitStructure.SPI_CPHA = SPI_CPHA_1Edge;
    SPI_InitStructure.SPI_NSS = SPI_NSS_Soft;
    SPI_InitStructure.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_2;
    SPI_InitStructure.SPI_FirstBit = SPI_FirstBit_MSB;
    SPI_InitStructure.SPI_CRCPolynomial = 7;
    SPI_Init(SPI1, &SPI_InitStructure);

    SPI_I2S_DMACmd(SPI1, SPI_I2S_DMAReq_Tx, ENABLE);

    SPI_Cmd(SPI1, ENABLE);



}






void BSP_DMA_Tx_Init(DMA_Channel_TypeDef *DMA_CHx, u32 ppadr, u32 memadr, u16 bufsize)
{
    DMA_InitTypeDef DMA_InitStructure = {0};

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    DMA_DeInit(DMA_CHx);

    DMA_InitStructure.DMA_PeripheralBaseAddr = ppadr;
    DMA_InitStructure.DMA_MemoryBaseAddr = memadr;
    DMA_InitStructure.DMA_DIR = DMA_DIR_PeripheralDST;
    DMA_InitStructure.DMA_BufferSize = bufsize;
    DMA_InitStructure.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    DMA_InitStructure.DMA_MemoryInc = DMA_MemoryInc_Enable;
    DMA_InitStructure.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    DMA_InitStructure.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
    DMA_InitStructure.DMA_Mode = DMA_Mode_Normal;
    DMA_InitStructure.DMA_Priority = DMA_Priority_VeryHigh;
    DMA_InitStructure.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA_CHx, &DMA_InitStructure);
}
