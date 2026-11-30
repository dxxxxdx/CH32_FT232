//
// Created by dxxdx on 2026/8/19.
//

#ifndef FPGAEXTBOARD_BSP_H
#define FPGAEXTBOARD_BSP_H


#include "ch32x035.h"


void GPIO_InitUnbondedPins_F8U6(void);

void BSP_GPIO_InitAll(void);

void BSP_SPI_Init(void);

void BSP_DMA_Tx_Init(DMA_Channel_TypeDef *DMA_CHx, u32 ppadr, u32 memadr, u16 bufsize);


#endif //FPGAEXTBOARD_BSP_H
