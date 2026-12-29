#include "usb_vcom.h"
#include "stm32f10x.h"
#include "Delay.h"

#if USB_LIBRARY_USE == USB_LIBRARY_GD32
#include "cdc_acm_core.h"
#include "usbd_lld_int.h"
#elif USB_LIBRARY_USE == USB_LIBRARY_STM32
#include "usb_init.h"
#include "hw_config.h"
#include "usb_mem.h"
#include "usb_regs.h"
#include "usb_desc.h"
#include "usb_sil.h"
#endif


/********************************************************
*                       变量                      
*********************************************************/
#if USB_LIBRARY_USE == USB_LIBRARY_GD32
usb_dev usbd_cdc;
#elif USB_LIBRARY_USE == USB_LIBRARY_STM32
/*
需要处理发送的逻辑处理
发送为入队等待发送
*/
Cascade_helper_t USB_Serial_Tx_inst;
#endif



//uint8_t Usb_tx_Buff[USB_TX_LENGTH_MAX];
uint8_t Usb_rx_buff[USB_RX_LENGTH_MAX];
uint16_t Usb_rx_length=0;
uint8_t time3_usbrx = 0;

/********************************************************
*                       变量                      
*********************************************************/


/********************************************************
*                       函数                      
*********************************************************/

#if USB_LIBRARY_USE == USB_LIBRARY_GD32
/*******************************************************************************
* Function Name : void USB_Config(void)
* Description   : USB系统初始化
* Input         : 
* Output        : 
* Other         : 
* Date          : 2014.11.28
*******************************************************************************/
void USB_Config(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure; 
	
	 /* Select USBCLK source */
	RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_1Div5);
	/* Enable the USB clock */
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USB, ENABLE);
	
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

//	/* Configure USB pull-up pin */
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	GPIO_ResetBits(GPIOB, GPIO_Pin_5);
	deca_sleep(500);
	GPIO_SetBits(GPIOB, GPIO_Pin_5);
	
	NVIC_InitStructure.NVIC_IRQChannel = USB_LP_CAN1_RX0_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
		
}

/*!
    \brief      this function handles USBD interrupt
    \param[in]  none
    \param[out] none
    \retval     none
*/
void USB_LP_CAN1_RX0_IRQHandler (void)
{
    usbd_isr();
}

#elif USB_LIBRARY_USE == USB_LIBRARY_STM32

void Cascade_commu_init(void) 
{
	SQueue_t *q = NULL;
	memset(&USB_Serial_Tx_inst,0,sizeof(USB_Serial_Tx_inst));
	q = SQueue_create();
	if(q != NULL)
	{
		USB_Serial_Tx_inst.send_queue = q;
	}
}

void Cascade_SendWrite_prepare(uint8_t *send_buff, uint8_t len)
{
	SQueue_enqueue(USB_Serial_Tx_inst.send_queue,send_buff,len);
}

Cascade_helper_t* Cascade_GetUsbTxCommu(void)
{
	return &USB_Serial_Tx_inst;
}

void USB_ST_Init(void)
{
	//复位虚拟串口
	USB_Port_Set(0);
	deca_sleep(700);
	USB_Port_Set(1);

	Cascade_commu_init();	//初始化极限队列
	Set_System();			//配置系统时钟
    Set_USBClock();
    USB_Interrupts_Config();	//使能中断
    USB_Init();				//USB系统初始化
}

/*******************************************************************************
* Function Name  : EP1_IN_Callback
* Description    :
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void EP1_IN_Callback (void)
{
    uint16_t len = 0;
    
    if (1 == MyVcom_Read_TxFlag())
    {
        Cascade_helper_t * c = NULL;
		c = Cascade_GetUsbTxCommu();
		if(SQueue_outqueue(c->send_queue, &c->Now_data))
		{
			UserToPMABufferCopy(c->Now_data.data_buff, ENDP1_TXADDR, c->Now_data.data_len);
			SetEPTxCount(ENDP1, c->Now_data.data_len);
			SetEPTxValid(ENDP1);

			MyVcom_Write_TxFlag(1);
		}
		else
        {
            MyVcom_Write_TxFlag(0);
        }
    }
}

/*******************************************************************************
* Function Name  : EP3_OUT_Callback
* Description    :
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
void EP3_OUT_Callback(void)
{
	static uint8_t buffter[VIRTUAL_COM_PORT_DATA_SIZE] = {0};

	uint16_t USB_Rx_Cnt;

	/* Get the received data buffer and update the counter */
	USB_Rx_Cnt = USB_SIL_Read(EP3_OUT, buffter);

	//获取接收到的数据
	Virtual_Serial_RecvData(buffter, USB_Rx_Cnt);
	
	/* Enable the receive of data on EP3 */
	SetEPRxValid(ENDP3);
}


#endif

/********************************************************
*                       函数                      
*********************************************************/



void Virtual_Serial_Init(void)
{
	#if USB_LIBRARY_USE == USB_LIBRARY_GD32
	USB_Config();	
	/* USB device configuration */
    usbd_init(&usbd_cdc, &cdc_desc, &cdc_class);	
	/* enabled USB pull-up */
    usbd_connect(&usbd_cdc);
	#elif USB_LIBRARY_USE == USB_LIBRARY_STM32
	USB_ST_Init();
	#endif
}

void Virtual_Serial_SendData(uint8_t *data,uint16_t length)
{
	
	#if USB_LIBRARY_USE == USB_LIBRARY_GD32
	user_usb_data_send(&usbd_cdc, data, length);
	#elif USB_LIBRARY_USE == USB_LIBRARY_STM32
	//分包处理
	if(length > 64)
	{
		uint8_t packetSendCnt = length / 64;
		uint8_t packetSendRem = length % 64;
		for(uint8_t i = 0 ;i < packetSendCnt; i++)
		{
			Cascade_SendWrite_prepare(&data[i*64], 64);
		}
		if(packetSendRem != 0)
		{
			Cascade_SendWrite_prepare(&data[length-packetSendRem], packetSendRem);
		}
	}
	else
		Cascade_SendWrite_prepare(data, length);
	#endif
	
}


void Virtual_Serial_RecvData(uint8_t *data, uint16_t length)
{
	if(Usb_rx_length + length < USB_RX_LENGTH_MAX)
	{
		memcpy(&Usb_rx_buff[Usb_rx_length],data,length);
		Usb_rx_length += length;
		time3_usbrx = 0;
	}
}


