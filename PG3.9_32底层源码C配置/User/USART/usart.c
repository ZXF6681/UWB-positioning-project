#include <stdio.h>
#include <string.h>

#include "usart.h"
#include "dma.h"
#include "main.h"
#include "usb_vcom.h"

uint8_t usart1_rx_buf[USART1_RX_LENGTH_MAX];//串口1的接收数据缓存
unsigned int usart1_rx_length=0;
uint8_t usart3_rx_buf[USART3_RX_LENGTH_MAX];
unsigned int usart3_rx_length=0;
uint8_t time3_usart1,time3_usart2,time3_usart3;//time3用于各串口接收的变量
uint8_t usart3_dma_tc = 1;

#if USART1_TX_DMA
extern uint8_t Usart1_Dma_Tx_Buf[USART_DMA_TX_BUF_LEN];
#endif

//串口1中断服务程序
void USART1_IRQHandler(void)
{	
  uint8_t res1;
	if(USART1->SR&(1<<5))//准备好接收数据了
	{	 
		res1=USART1->DR;		
		time3_usart1 = 0;
		usart1_rx_buf[usart1_rx_length] = res1;
		if(usart1_rx_length < USART1_RX_LENGTH_MAX)
			usart1_rx_length++;
	}
} 
			
void USART3_IRQHandler(void)
{	
	uint8_t res;
	if(USART3->SR&(1<<5))//准备好接收数据了
	{	 
		res=USART3->DR;		
		time3_usart3 = 0;
		usart3_rx_buf[usart3_rx_length] = res;
		if(usart3_rx_length < USART3_RX_LENGTH_MAX)
			usart3_rx_length++;
	}
} 


//初始化IO 串口1
//pclk2:PCLK2时钟频率(Mhz)
//bound:波特率
//CHECK OK
//091209
void Usart1_Init(unsigned long pclk2)
{  	 
	USART_InitTypeDef USART_InitStructure;
	GPIO_InitTypeDef GPIO_InitStructure;

	USART_InitStructure.USART_BaudRate = pclk2 ;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;

	/* Enable the USART1 Pins Software Remapping */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);

	/* Configure USART Tx as alternate function push-pull */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* Configure USART Rx as input floating */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPD;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* USART configuration */
	USART_Init(USART1, &USART_InitStructure);

	// Enable USART1 Receive interrupts 使能串口接收中断 	 
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);     
	USART_Cmd(USART1, ENABLE);
	
}

void Usart1_Sendchar(uint16_t ch) 
{
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
	USART_SendData(USART1, ch);
	while (USART_GetFlagStatus(USART1, USART_FLAG_TC) == RESET);
}


void Usart1_SendString(unsigned char *data,unsigned int num)//串口1发送字符串
{
	unsigned int i;
	#if !USART1_TX_DMA
	for(i = 0;i < num;i++)
	{
		Usart1_Sendchar(data[i]);
	}
	#else
	//	//检查是否上一次DMA发送到串口是否已经完成了 不然两次发送过近会覆盖上一次数据
	while(DMA_GetFlagStatus(DMA1_FLAG_TC4) != RESET)
	{
		DMA_ClearFlag(DMA1_FLAG_TC4);
		break;
	}
	while (USART_GetFlagStatus(USART1, USART_FLAG_TC) == RESET){};
	memset(Usart1_Dma_Tx_Buf,0,sizeof(Usart1_Dma_Tx_Buf));	
	for(i = 0;i < num;i++)
	{
		Usart1_Dma_Tx_Buf[i]=data[i];		
		//U1SendChar(data[i]);
	}
	DMA1_Tx_Enable(num);
	#endif	
}


#if USART3_TX_DMA
extern uint8_t Usart3_Dma_Tx_Buf[USART_DMA_TX_BUF_LEN];
#endif



//初始化IO 串口3
//pclk2:PCLK2时钟频率(Mhz)
//bound:波特率
//CHECK OK
//091209
void Usart3_Init(unsigned long pclk2)
{  	 
	USART_InitTypeDef USART_InitStructure;
	GPIO_InitTypeDef GPIO_InitStructure;
	
	USART_InitStructure.USART_BaudRate = pclk2 ;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

   //串口使用的GPIO口配置  
   // Configure USART2 Rx (PB.11) as input floating    
   GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;  
   GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPD;  
   GPIO_Init(GPIOB, &GPIO_InitStructure);  
  
   // Configure USART2 Tx (PB.10) as alternate function push-pull  
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;  
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;  
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;  
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* USART configuration */
	USART_Init(USART3, &USART_InitStructure);

	// Enable USART1 Receive interrupts 使能串口接收中断
	USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
	USART_Cmd(USART3, ENABLE);
	
}

void Usart3_Sendchar(uint16_t ch) 
{
	while (USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
	USART_SendData(USART3, ch);
	while (USART_GetFlagStatus(USART3, USART_FLAG_TC) == RESET);
}

//extern uint8_t Usart_Dma_Tx_Buf[USART_DMA_TX_BUF_LEN];

void Usart3_SendString(unsigned char *data,unsigned int num)//串口1发送字符串
{
	#if USART3_USE_USB == 0
	unsigned int i;
	#if !USART3_TX_DMA
	for(i = 0;i < num;i++)
	{
		Usart3_Sendchar(data[i]);
	}
	#else
	//	//检查是否上一次DMA发送到串口是否已经完成了 不然两次发送过近会覆盖上一次数据
	while(DMA_GetFlagStatus(DMA1_FLAG_TC2) != RESET)
	{
		DMA_ClearFlag(DMA1_FLAG_TC2);
		break;
	}
	while (USART_GetFlagStatus(USART3, USART_FLAG_TC) == RESET){};
	memset(Usart3_Dma_Tx_Buf,0,sizeof(Usart3_Dma_Tx_Buf));	
	for(i = 0;i < num;i++)	
		Usart3_Dma_Tx_Buf[i]=data[i];		
	
	DMA3_Tx_Enable(num);
	#endif
	#else
	Virtual_Serial_SendData(data,num);
	#endif
}



///重定向c库函数printf到串口DEBUG_USART，重定向后可使用printf函数
int fputc(int ch, FILE *f)
{
	Usart1_Sendchar(ch);
	Usart3_Sendchar(ch);				
	return (ch);
}


///重定向c库函数scanf到串口DEBUG_USART，重写向后可使用scanf、getchar等函数
int fgetc(FILE *f)
{
	/* 等待串口输入数据 */
	while (USART_GetFlagStatus(USART3, USART_FLAG_RXNE) == RESET);
	return (int)USART_ReceiveData(USART3);
}




