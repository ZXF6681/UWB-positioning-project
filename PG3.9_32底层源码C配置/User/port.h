/*! ----------------------------------------------------------------------------
 * @file    port.h
 * @brief   HW specific definitions and functions for portability
 *
 * @attention
 *
 * Copyright 2015-2020 (c) DecaWave Ltd, Dublin, Ireland.
 *
 * All rights reserved.
 *
 * @author DecaWave
 */


#ifndef PORT_H_
#define PORT_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <string.h>
//#include <compiler.h>

#include "stm32f10x.h"


/* DW IC IRQ (EXTI15_10_IRQ) handler type. */
typedef void (*port_dwic_isr_t)(void);

/*! ------------------------------------------------------------------------------------------------------------------
 * @fn port_set_DWIC_isr()
 *
 * @brief This function is used to install the handling function for DW1000 IRQ.
 *
 * NOTE:
 *   - As EXTI9_5_IRQHandler does not check that port_deca_isr is not null, the user application must ensure that a
 *     proper handler is set by calling this function before any DW1000 IRQ occurs!
 *   - This function makes sure the DW1000 IRQ line is deactivated while the handler is installed.
 *
 * @param deca_isr function pointer to DW1000 interrupt handler to install
 *
 * @return none
 */
void port_set_dwic_isr(port_dwic_isr_t isr);


//extern app_t    app;





ITStatus EXTI_GetITEnStatus(IRQn_Type IRQn);
/*! ------------------------------------------------------------------------------------------------------------------
 * @fn peripherals_init()
 *
 * @brief Initialise all peripherals.
 *
 * @param none
 *
 * @return none
 */
void peripherals_init (void);



/************************** define  *******************************/
#undef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC 1000000  //选择us级别的时钟

/* 直接操作寄存器控制IO */
#define	digitalHi(p,i)			   {p->BSRR=i;}		//输出高电平
#define digitalLo(p,i)			   {p->BRR=i;}		//输出低电平
#define digitalToggle(p,i)	   		{p->ODR ^=i;}		//输出反转状态

#define LED_PIN                 GPIO_Pin_1
#define LED_GPIO              	GPIOB
#define LED_ON()                digitalHi(LED_GPIO,LED_PIN)
#define LED_OFF()               digitalLo(LED_GPIO,LED_PIN)
#define LED_TOGGLE()            digitalToggle(LED_GPIO,LED_PIN)

#define DW_EXTON_PIN            GPIO_Pin_0
#define DW_EXTON_GPIO           GPIOA
#define EXTON_OPEN()            digitalHi(DW_EXTON_GPIO,DW_EXTON_PIN)
#define EXTON_CLOSE()           digitalLo(DW_EXTON_GPIO,DW_EXTON_PIN) 

#define KEY_MODE_PIN            GPIO_Pin_14
#define KEY_SET_PIN             GPIO_Pin_15
#define KEY_GPIO                GPIOB
#define Read_KEY_MODE()         GPIO_ReadInputDataBit(KEY_GPIO,KEY_MODE_PIN)
#define Read_KEY_SET()          GPIO_ReadInputDataBit(KEY_GPIO,KEY_SET_PIN)

#define DW_RESET_PIN				  	GPIO_Pin_2
#define DW_RESET_GPIO			      GPIOA
#define DECARSTIRQ_EXTI         EXTI_Line2
#define DECARSTIRQ_EXTI_PORT    GPIO_PortSourceGPIOA
#define DECARSTIRQ_EXTI_PIN     GPIO_PinSource2
#define DECARSTIRQ_EXTI_IRQn    EXTI2_IRQn

#define DW_WAKEUP_PIN         GPIO_Pin_1
#define DW_WAKEUP_GPIO        GPIOA
#define DW_WAKEUP_HIGH()      digitalHi(DW_WAKEUP_GPIO,DW_WAKEUP_PIN)
#define DW_WAKEUP_LOW()       digitalLo(DW_WAKEUP_GPIO,DW_WAKEUP_PIN)

#define DW_NSS_PIN            GPIO_Pin_4
#define DW_NSS_GPIO           GPIOA

#define DECAIRQ_EXTI_USEIRQ         0

#ifdef DECAIRQ_EXTI_USEIRQ

#define DECAIRQ                     GPIO_Pin_3
#define DECAIRQ_GPIO                GPIOA
#define DECAIRQ_EXTI                EXTI_Line3
#define DECAIRQ_EXTI_PORT           GPIO_PortSourceGPIOA
#define DECAIRQ_EXTI_PIN            GPIO_PinSource3
#define DECAIRQ_EXTI_IRQn           EXTI3_IRQn

#define port_GetEXT_IRQStatus()     EXTI_GetITEnStatus(DECAIRQ_EXTI_IRQn)
#define port_DisableEXT_IRQ()       NVIC_DisableIRQ(DECAIRQ_EXTI_IRQn)
#define port_EnableEXT_IRQ()        NVIC_EnableIRQ(DECAIRQ_EXTI_IRQn)
#define port_CheckEXT_IRQ()         GPIO_ReadInputDataBit(DECAIRQ_GPIO, DECAIRQ)

#endif



/************************** define  *******************************/


/* NSS pin is SW controllable */
#define port_SPIx_set_chip_select()     digitalHi(DW_NSS_GPIO_Port,DW_NSS_Pin)   
#define port_SPIx_clear_chip_select()   digitalLo(DW_NSS_GPIO_Port,DW_NSS_Pin)



/****************************************************************************//**
 *
 *                              port function prototypes
 *
 *******************************************************************************/

//int usleep(useconds_t usec);

//void Sleep(uint32_t Delay);
//unsigned long portGetTickCnt(void);


//void port_set_dw_ic_spi_slowrate(void);
//void port_set_dw_ic_spi_fastrate(void);

void process_dwRSTn_irq(void);
void process_deca_irq(void);


//void spi_peripheral_init(void);

void setup_DWICRSTnIRQ(int enable);

void reset_DWIC(void);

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
void wakeup_device_with_io(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_H_ */


