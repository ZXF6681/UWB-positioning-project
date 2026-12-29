/*! ----------------------------------------------------------------------------
 * @file    port.c
 * @brief   HW specific definitions and functions for portability
 *
 * @attention
 *
 * Copyright 2016-2020 (c) DecaWave Ltd, Dublin, Ireland.
 *
 * All rights reserved.
 *
 * @author DecaWave
 */

#include "port.h"
#include "main.h"
#include "spi.h"
#include "Delay.h"
#include "usart.h"
#include "dma.h"
#include "oled.h"
#include "timer.h"
#include "stmflash.h"
#include "usb_vcom.h"

#if DECAIRQ_EXTI_USEIRQ
/* DW IC IRQ handler definition. */
static port_dwic_isr_t port_dwic_isr = NULL;
#endif

/******************************************************************************
												   RCC时钟初始化设置
*******************************************************************************/
void RCC_Configuration(void)
{
	ErrorStatus HSEStartUpStatus;
	RCC_ClocksTypeDef RCC_ClockFreq;

	/* RCC system reset(for debug purpose) */
	RCC_DeInit();

	/* Enable HSE */
	RCC_HSEConfig(RCC_HSE_ON);

	/* Wait till HSE is ready */
	HSEStartUpStatus = RCC_WaitForHSEStartUp();

	if(HSEStartUpStatus != ERROR)
	{
		SystemInit();
		
		/* Enable Prefetch Buffer */
		FLASH_PrefetchBufferCmd(FLASH_PrefetchBuffer_Enable);

		/****************************************************************/
		/* HSE=16Mhz 在系统时钟配置需要加上除以2然后倍频到72Mhz 
		 * HCLK=72MHz, PCLK2=72MHz, PCLK1=36MHz 						*/
		/****************************************************************/
		/* Flash 2 wait state */
		FLASH_SetLatency(FLASH_Latency_2);
		/* HCLK = SYSCLK AHP时钟*/
		RCC_HCLKConfig(RCC_SYSCLK_Div1);
		/* PCLK2 = HCLK APB2时钟为72M*/
		RCC_PCLK2Config(RCC_HCLK_Div1);
		/* PCLK1 = HCLK/2 APB1时钟为36Mhz*/
		RCC_PCLK1Config(RCC_HCLK_Div2);
		/*  ADCCLK = PCLK2/6 ADC时钟不能大于14Mhz */
		RCC_ADCCLKConfig(RCC_PCLK2_Div6);
	}

	RCC_GetClocksFreq(&RCC_ClockFreq);

	/* Enable SPI1 clock */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1, ENABLE);

	/* Enable GPIOs clocks */
	RCC_APB2PeriphClockCmd(
						RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
						RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOD |
						RCC_APB2Periph_GPIOE | RCC_APB2Periph_AFIO,
						ENABLE);
}

/******************************************************************************
										    系统计时器初始化设置
*******************************************************************************/
void SysTick_Configuration(void)
{
	SysTick_Config(SystemCoreClock / CLOCKS_PER_SEC);	
}

/******************************************************************************
												  GPIO初始化设置
*******************************************************************************/
void GPIO_Configuration(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	/* Configure all unused GPIO port pins in Analog Input mode (floating input
	* trigger OFF), this will reduce the power consumption and increase the device
	* immunity against EMI/EMC */

	// Enable GPIOs clocks
	RCC_APB2PeriphClockCmd(
						RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
						RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO,
						ENABLE);

	// Set all GPIO pins as analog inputs
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_All;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AIN;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE); 
  
	//LED初始化
	GPIO_InitStructure.GPIO_Pin = LED_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(LED_GPIO, &GPIO_InitStructure);

	//EXTON
	GPIO_InitStructure.GPIO_Pin = DW_EXTON_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DW_EXTON_GPIO, &GPIO_InitStructure);
//	EXTON_OPEN();
	//RESET				 	
	GPIO_InitStructure.GPIO_Pin = DW_RESET_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;  //OD PP
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_10MHz;  //最低 GPIO_Speed_50MHz
	GPIO_Init(DW_RESET_GPIO, &GPIO_InitStructure);					
	//WAKEUP
	GPIO_InitStructure.GPIO_Pin = DW_WAKEUP_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_10MHz;
	GPIO_Init(DW_WAKEUP_GPIO, &GPIO_InitStructure);
	//  GPIO_SetBits(DW_NSS_GPIO, DW_NSS_PIN);

	//OLED显示屏					
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12|GPIO_Pin_13;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	GPIO_SetBits(GPIOB,GPIO_Pin_12|GPIO_Pin_13);						 //PB12,PB13 OUT  输出高					
					
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8;	 
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; 		 //推挽输出
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;//速度50MHz
	GPIO_Init(GPIOA, &GPIO_InitStructure);	  //初始化PA8					
						
	//按键初始化
	GPIO_InitStructure.GPIO_Pin = KEY_MODE_PIN | KEY_SET_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;       //上拉输入
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(KEY_GPIO, &GPIO_InitStructure);
	GPIO_SetBits(KEY_GPIO,KEY_MODE_PIN | KEY_SET_PIN);						 
	
	#if DECAIRQ_EXTI_USEIRQ
	GPIO_InitStructure.GPIO_Pin = DECAIRQ;
	GPIO_InitStructure.GPIO_Mode = 	GPIO_Mode_IPD;	//IRQ pin should be Pull Down to prevent unnecessary EXT IRQ while DW1000 goes to sleep mode
	GPIO_Init(DECAIRQ_GPIO, &GPIO_InitStructure);
	#endif
	
}

/******************************************************************************
												 中断初始化设置
*******************************************************************************/
void NVIC_Configuration(void)
{
	NVIC_InitTypeDef NVIC_InitStructure;	
	NVIC_SetPriorityGrouping(NVIC_PriorityGroup_4);  //全部都是抢占优先级 没有子优先级
	
  #if DECAIRQ_EXTI_USEIRQ
	EXTI_InitTypeDef EXTI_InitStructure;
		/* Connect EXTI Line to GPIO Pin */
	GPIO_EXTILineConfig(DECAIRQ_EXTI_PORT, DECAIRQ_EXTI_PIN);
	/* Configure EXTI line */
	EXTI_InitStructure.EXTI_Line = DECAIRQ_EXTI;
	EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
	EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;	//MPW3 IRQ polarity is high by default
	EXTI_InitStructure.EXTI_LineCmd = ENABLE;
	EXTI_Init(&EXTI_InitStructure);	

	/* Enable and set EXTI Interrupt to the lowest priority */
	NVIC_InitStructure.NVIC_IRQChannel = DECAIRQ_EXTI_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 15;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
	#endif
		
	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);


	NVIC_InitStructure.NVIC_IRQChannel = TIM2_IRQn;  //TIM2中断
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;  //先占优先级0级
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;  //从优先级3级
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE; //IRQ通道被使能
	NVIC_Init(&NVIC_InitStructure);  //初始化NVIC寄存器

	//中断优先级NVIC设置
	NVIC_InitStructure.NVIC_IRQChannel = TIM3_IRQn;  //TIM3中断
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 3;  //先占优先级0级
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;  //从优先级3级
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE; //IRQ通道被使能
	NVIC_Init(&NVIC_InitStructure);  //初始化NVIC寄存器

}


/****************************************************************************//**
 *
 *                              Configuration section
 *
 *******************************************************************************/

/* @fn    peripherals_init
 * */
void peripherals_init (void)
{
	RCC_Configuration();
	SysTick_Configuration();
	GPIO_Configuration();
	NVIC_Configuration();
	SPI_Configuration();
	FLASH_read();
	Usart1_Init(MODBUS_BaudRate[Flash_Usart_BaudRate]);
	DMA1_Usart1_Config();
	#if USART3_USE_USB == 0
	Usart3_Init(MODBUS_BaudRate[Flash_Usart_BaudRate]);
	DMA1_Usart3_Config();
	#else
	Virtual_Serial_Init();
	#endif
	TIM3_Int_Init(1,3599);//10Khz的计数频率，计数5K次为500ms    计算串口接收等待时间
	//	TIM2_Int_Init(1,3599);//10Khz的计数频率，计数5K次为500ms    计算测距等待时间
	TIM4_Int_Init(20-1,3599);  //记录时间戳定时器-测试用

	OLED_Init();			//初始化OLED  
	OLED_Clear(); 
	OLED_display();
}



/**
  * @brief  Checks whether the specified IRQn line is enabled or not.
  * @param  IRQn: specifies the IRQn line to check.
  * @return "0" when IRQn is "not enabled" and !0 otherwise
  */
ITStatus EXTI_GetITEnStatus(IRQn_Type IRQn)
{
	return ((NVIC->ISER[(((uint32_t)(int32_t)IRQn) >> 5UL)] &\
		(uint32_t)(1UL << (((uint32_t)(int32_t)IRQn) & 0x1FUL)) ) == (uint32_t)RESET)?(RESET):(SET);
}

/* @fn      reset_DW IC
 * @brief   DW_RESET pin on DW IC has 2 functions
 *          In general it is output, but it also can be used to reset the digital
 *          part of DW IC by driving this pin low.
 *          Note, the DW_RESET pin should not be driven high externally.
 * */
void reset_DWIC(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	// Enable GPIO used for DW1000 reset
	GPIO_InitStructure.GPIO_Pin = DW_RESET_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;  //OD PP
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;  //最低 GPIO_Speed_50MHz
	GPIO_Init(DW_RESET_GPIO, &GPIO_InitStructure);
	
  //drive the RSTn pin low
	GPIO_ResetBits(DW_RESET_GPIO, DW_RESET_PIN);

	Delay_us(1);

	//put the pin back to output open-drain (not active)
	setup_DWICRSTnIRQ(0);
	
	Delay_ms(2);

}

/* @fn      setup_DWICRSTnIRQ
 * @brief   setup the DW_RESET pin mode
 *          0 - output Open collector mode
 *          !0 - input mode with connected EXTI0 IRQ
 * */
void setup_DWICRSTnIRQ(int enable)
{	
  GPIO_InitTypeDef GPIO_InitStruct;
  EXTI_InitTypeDef EXTI_InitStructure;
	
	if(enable)
	{
		// Enable GPIO used as DECA RESET for interrupt
		GPIO_InitStruct.GPIO_Pin = DW_RESET_PIN;
		GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IN_FLOATING;
		GPIO_Init(DW_RESET_GPIO, &GPIO_InitStruct);

		/* Connect EXTI Line to GPIO Pin */
		GPIO_EXTILineConfig(DECARSTIRQ_EXTI_PORT, DECARSTIRQ_EXTI_PIN);

		/* Configure EXTI line */
		EXTI_InitStructure.EXTI_Line = DECARSTIRQ_EXTI;
		EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
		EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;	//上升沿触发
		EXTI_InitStructure.EXTI_LineCmd = ENABLE;
		EXTI_Init(&EXTI_InitStructure);	
	}
	else
	{		
		/* Configure EXTI line */
		EXTI_InitStructure.EXTI_Line = DECARSTIRQ_EXTI;
		EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
		EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;	
		EXTI_InitStructure.EXTI_LineCmd = DISABLE;  //失能外部中断
		EXTI_Init(&EXTI_InitStructure);

		//put the pin back to tri-state ... as
		//output open-drain (not active)
		GPIO_InitStruct.GPIO_Pin = DW_RESET_PIN;
		GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_OD;
		GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
		GPIO_Init(DW_RESET_GPIO, &GPIO_InitStruct);
		GPIO_SetBits(DW_RESET_GPIO, DW_RESET_PIN);
	}
}

/*! ------------------------------------------------------------------------------------------------------------------
* @fn wakeup_device_with_io()
*
* @brief This function wakes up the device by toggling io with a delay.
*
* input None
*
* output -None
*
*/
void wakeup_device_with_io(void)
{
	DW_WAKEUP_HIGH();
	Delay_ms(1);
	DW_WAKEUP_LOW();
	
}

/****************************************************************************//**
 *
 *                              IRQ section
 *
 *******************************************************************************/
#if DECAIRQ_EXTI_USEIRQ

/* @fn      process_deca_irq
 * @brief   main call-back for processing of DW3000 IRQ
 *          it re-enters the IRQ routing and processes all events.
 *          After processing of all events, DW3000 will clear the IRQ line.
 * */
__INLINE void process_deca_irq(void)
{
    while(port_CheckEXT_IRQ() != 0)
    {
        if(port_dwic_isr)
        {
            port_dwic_isr();
        }
    } //while DW3000 IRQ line active
}


///* @fn      port_DisableEXT_IRQ
// * @brief   wrapper to disable DW_IRQ pin IRQ
// *          in current implementation it disables all IRQ from lines 5:9
// * */
//__INLINE void port_DisableEXT_IRQ(void)
//{
//    NVIC_DisableIRQ(DECAIRQ_EXTI_IRQn);
//}

///* @fn      port_EnableEXT_IRQ
// * @brief   wrapper to enable DW_IRQ pin IRQ
// *          in current implementation it enables all IRQ from lines 5:9
// * */
//__INLINE void port_EnableEXT_IRQ(void)
//{
//    NVIC_EnableIRQ(DECAIRQ_EXTI_IRQn);
//}


///* @fn      port_GetEXT_IRQStatus
// * @brief   wrapper to read a DW_IRQ pin IRQ status
// * */
//__INLINE uint32_t port_GetEXT_IRQStatus(void)
//{
//    return EXTI_GetITEnStatus(DECAIRQ_EXTI_IRQn);
//}


///* @fn      port_CheckEXT_IRQ
// * @brief   wrapper to read DW_IRQ input pin state
// * */
//__INLINE uint32_t port_CheckEXT_IRQ(void)
//{
//    return GPIO_ReadInputData(DECAIRQ_GPIO, DECAIRQ);
//}

/*! ------------------------------------------------------------------------------------------------------------------
 * @fn port_set_dwic_isr()
 *
 * @brief This function is used to install the handling function for DW IC IRQ.
 *
 * NOTE:
 *   - The user application shall ensure that a proper handler is set by calling this function before any DW IC IRQ occurs.
 *   - This function deactivates the DW IC IRQ line while the handler is installed.
 *
 * @param deca_isr function pointer to DW IC interrupt handler to install
 *
 * @return none
 */
void port_set_dwic_isr(port_dwic_isr_t dwic_isr)
{
    /* Check DW IC IRQ activation status. */
    ITStatus en = port_GetEXT_IRQStatus();

    /* If needed, deactivate DW IC IRQ during the installation of the new handler. */
    port_DisableEXT_IRQ();

    port_dwic_isr = dwic_isr;

    if (!en)
    {
        port_EnableEXT_IRQ();
    }
}
#endif
/****************************************************************************//**
 *
 *                              END OF IRQ section
 *
 *******************************************************************************/


