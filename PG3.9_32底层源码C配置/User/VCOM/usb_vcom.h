#ifndef __USB_VCOM_H
#define	__USB_VCOM_H	   

#include <stdint.h>
#include "main.h"



#if USB_LIBRARY_USE == USB_LIBRARY_STM32
#include "SQueue.h"

typedef struct
{
	SQueue_t* send_queue;
	SQueue_data_t Now_data;
	uint8_t message_handle_flag;
}Cascade_helper_t;

void Cascade_SendWrite_prepare(uint8_t *send_buff, uint8_t len);
void Cascade_commu_init(void);
Cascade_helper_t* Cascade_GetUsbTxCommu(void);

#endif

#define USB_RX_LENGTH_MAX 256
#define USB_TX_LENGTH_MAX 256

extern uint8_t time3_usbrx;

void Virtual_Serial_Init(void);
void Virtual_Serial_SendData(uint8_t *data,uint16_t length);
void Virtual_Serial_RecvData(uint8_t *data,uint16_t length);
#endif
