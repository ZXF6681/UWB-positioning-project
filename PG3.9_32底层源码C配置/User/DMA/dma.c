#include "dma.h"
#include "usart.h"

uint8_t Usart1_Dma_Tx_Buf[USART_DMA_TX_BUF_LEN];
uint8_t Usart3_Dma_Tx_Buf[USART_DMA_TX_BUF_LEN];


//DMA1的各通道配置
//这里的传输形式是固定的,这点要根据不同的情况来修改
//从存储器->外设模式/8位数据宽度/存储器增量模式
//DMA_CHx:DMA通道CHx
//cpar:外设地址
//cmar:存储器地址
//cndtr:数据传输量 
void DMA1_Usart1_Config(void)
{
	#if USART1_TX_DMA
	DMA_InitTypeDef DMA_InitStructure;

 	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);	//使能DMA传输	
		
	DMA_InitStructure.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;  //数据宽度为8位
	DMA_InitStructure.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte; //数据宽度为8位
	DMA_InitStructure.DMA_PeripheralInc = DMA_PeripheralInc_Disable;  //外设地址寄存器不变
	DMA_InitStructure.DMA_MemoryInc = DMA_MemoryInc_Enable;  //内存地址寄存器递增
	DMA_InitStructure.DMA_Mode = DMA_Mode_Normal;  //工作在正常缓存模式
	DMA_InitStructure.DMA_M2M = DMA_M2M_Disable;  //DMA通道x没有设置为内存到内存传输

	/* 发送配置 */
	DMA_DeInit(USART1_TX_DMACHANNEL);   //将DMA的通道4寄存器重设为缺省值 Usart1Tx	
	DMA_InitStructure.DMA_BufferSize = USART_DMA_TX_BUF_LEN;  //DMA通道的DMA缓存的大小
	DMA_InitStructure.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DR;  //DMA外设ADC基地址
	DMA_InitStructure.DMA_MemoryBaseAddr = (uint32_t)Usart1_Dma_Tx_Buf;  //DMA内存基地址
	DMA_InitStructure.DMA_DIR = DMA_DIR_PeripheralDST;  //数据传输方向，从内存读取发送到外设
	DMA_InitStructure.DMA_Priority = DMA_Priority_VeryHigh; //DMA通道 x拥有中优先级 
	DMA_Init(USART1_TX_DMACHANNEL, &DMA_InitStructure);  //根据DMA_InitStruct中指定的参数初始化DMA的通道USART1_Tx_DMA_Channel所标识的寄存器
	DMA_ClearFlag(DMA1_FLAG_TC4);
	USART_DMACmd(USART1,USART_DMAReq_Tx,ENABLE);

	#endif
}


//DMA1的各通道配置
//这里的传输形式是固定的,这点要根据不同的情况来修改
//从存储器->外设模式/8位数据宽度/存储器增量模式
//DMA_CHx:DMA通道CHx
//cpar:外设地址
//cmar:存储器地址
//cndtr:数据传输量 
void DMA1_Usart3_Config(void)
{
	#if USART3_TX_DMA
	DMA_InitTypeDef DMA_InitStructure;

 	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);	//使能DMA传输	
		
	DMA_InitStructure.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;  //数据宽度为8位
	DMA_InitStructure.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte; //数据宽度为8位
	DMA_InitStructure.DMA_PeripheralInc = DMA_PeripheralInc_Disable;  //外设地址寄存器不变
	DMA_InitStructure.DMA_MemoryInc = DMA_MemoryInc_Enable;  //内存地址寄存器递增
	DMA_InitStructure.DMA_Mode = DMA_Mode_Normal;  //工作在正常缓存模式
	DMA_InitStructure.DMA_M2M = DMA_M2M_Disable;  //DMA通道x没有设置为内存到内存传输

	/* 发送配置 */
	DMA_DeInit(USART3_TX_DMACHANNEL);   //将DMA的通道2寄存器重设为缺省值 Usart3Tx	
	DMA_InitStructure.DMA_BufferSize = USART_DMA_TX_BUF_LEN;  //DMA通道的DMA缓存的大小
	DMA_InitStructure.DMA_PeripheralBaseAddr = (uint32_t)&USART3->DR;  //DMA外设ADC基地址
	DMA_InitStructure.DMA_MemoryBaseAddr = (uint32_t)Usart3_Dma_Tx_Buf;  //DMA内存基地址
	DMA_InitStructure.DMA_DIR = DMA_DIR_PeripheralDST;  //数据传输方向，从内存读取发送到外设
	DMA_InitStructure.DMA_Priority = DMA_Priority_VeryHigh; //DMA通道 x拥有中优先级 
	DMA_Init(USART3_TX_DMACHANNEL, &DMA_InitStructure);  //根据DMA_InitStruct中指定的参数初始化DMA的通道USART1_Tx_DMA_Channel所标识的寄存器
	DMA_ClearFlag(DMA1_FLAG_TC2);
	USART_DMACmd(USART3,USART_DMAReq_Tx,ENABLE);

	#endif
}



void DMA1_Channel4_IRQHandler(void)
{
	if(DMA_GetITStatus(DMA1_IT_TC4) == SET)
	{
		//发送完成
		DMA_ClearFlag(DMA1_IT_TC4);
		DMA_Cmd(USART1_TX_DMACHANNEL, DISABLE);  //关闭USART1 TX DMA1 所指示的通道
	}
}


//开启一次DMA传输
void DMA1_Tx_Enable(uint16_t len)
{
	DMA_Cmd(USART1_TX_DMACHANNEL, DISABLE );  //关闭USART1 TX DMA1 所指示的通道      
 	DMA_SetCurrDataCounter(USART1_TX_DMACHANNEL,len);//DMA通道的DMA缓存的大小
 	DMA_Cmd(USART1_TX_DMACHANNEL, ENABLE);  //使能USART1 TX DMA1 所指示的通道 	
}

//开启一次DMA传输
void DMA3_Tx_Enable(uint16_t len)
{
	DMA_Cmd(USART3_TX_DMACHANNEL, DISABLE );  //关闭USART3 TX DMA1 所指示的通道      
 	DMA_SetCurrDataCounter(USART3_TX_DMACHANNEL,len);//DMA通道的DMA缓存的大小
 	DMA_Cmd(USART3_TX_DMACHANNEL, ENABLE);  //使能USART3 TX DMA1 所指示的通道 	
}


