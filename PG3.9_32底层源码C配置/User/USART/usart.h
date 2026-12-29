#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"	


//串口数据接收缓存长度 
#define USART1_RX_LENGTH_MAX    256
#define USART3_RX_LENGTH_MAX    256

extern unsigned char usart1_rx_buf[USART1_RX_LENGTH_MAX];//串口1的接收数据缓存
extern unsigned int usart1_rx_length;
extern unsigned char usart3_rx_buf[USART3_RX_LENGTH_MAX];
extern unsigned int usart3_rx_length;
extern unsigned char time3_usart1,time3_usart2,time3_usart3;

void Usart1_Init(unsigned long pclk2);
void Usart1_Sendchar(uint16_t ch);
void Usart1_SendString(unsigned char *data,unsigned int num);
void Usart1_rx_Clear(void);

void Usart3_Init(unsigned long pclk2);
void Usart3_Sendchar(uint16_t ch);
void Usart3_SendString(unsigned char *data,unsigned int num);
void Usart3_rx_Clear(void);


void printf_dma(char *fmt,...);

#endif	


