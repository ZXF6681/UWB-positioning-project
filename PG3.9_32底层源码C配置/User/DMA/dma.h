#ifndef __DMA_H
#define	__DMA_H	   

#include "stm32f10x.h"

#define USART_DMA_TX_BUF_LEN 256

#define USART1_TX_DMA 1
#define USART3_TX_DMA 1

#define USART1_TX_DMACHANNEL DMA1_Channel4
#define USART3_TX_DMACHANNEL DMA1_Channel2

void DMA1_Usart1_Config(void);
void DMA1_Tx_Enable(uint16_t len);
void DMA1_Usart3_Config(void);
void DMA3_Tx_Enable(uint16_t len);
#endif
