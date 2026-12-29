#include "AT.h"
#include "usart.h"
#include "string.h"
#include "usb_vcom.h"

unsigned char AT_Return_Ok[4] = {'O','K','\r','\n'};
unsigned char AT_Return_error[7] = {'E','R','R','O','R','\r','\n'};
//unsigned char AT_Return_Print[14] = {'A','T','+','P','r','i','n','t','M','o','d','e','\r','\n'};
unsigned char AT_Return_Send[13] = {'A','T','+','D','a','t','a','S','e','n','d','\r','\n'};

extern uint8_t Usb_rx_buff[USB_RX_LENGTH_MAX];
extern uint16_t Usb_rx_length;


void AT_Return(int usartNum, int Mode, int At_read_flag)
{
	switch(Mode)
	{
		
//		case AT_MODE_PRINT:
		case AT_MODE_DATASEND:	
		{
			if(At_read_flag == 0)
			{
				if(usartNum == 1)
					Usart1_SendString(AT_Return_error,sizeof(AT_Return_error));
				if(usartNum == 3)
					Usart3_SendString(AT_Return_error,sizeof(AT_Return_error));
			}
			else
			{
				if(usartNum == 1)
					Usart1_SendString(AT_Return_Ok,sizeof(AT_Return_Ok));
				if(usartNum == 3)
					Usart3_SendString(AT_Return_Ok,sizeof(AT_Return_Ok));
			}
			break;
		}
		
		case AT_MODE_ASK:
		{
			if(usartNum == 1)
			{
//				Usart1_SendString(AT_Return_Print,sizeof(AT_Return_Print));
				Usart1_SendString(AT_Return_Send,sizeof(AT_Return_Send));
			}
			if(usartNum == 3)
			{
//				Usart3_SendString(AT_Return_Print,sizeof(AT_Return_Print));
				Usart3_SendString(AT_Return_Send,sizeof(AT_Return_Send));
			}				
			break;
		}
	}
}


//AT读取指令
void AT_Read(unsigned char *buf, int length, int usartNum)
{
	int Read_Flag = 1;   //0 error 1 good
	if(buf[3] == '?')
		AT_Return(usartNum, AT_MODE_ASK,1);	
	else if(buf[3] == 'D' && buf[4] == 'a' && buf[5] == 't' && buf[6] == 'a' && buf[7] == 'S'
			 && buf[8] == 'e' && buf[9] == 'n' && buf[10] == 'd' && buf[11] == '=')
	{
		//找到所有的双引号位置
		u8 i;
		u8 check_index[4] = {0};
		int check_num = 0;
		Uwb_commu_data_send_t sender; //新建一个发送方结构体对象缓存赋值
		for(i=0;i<length;i++)
		{
			if(buf[i] == '"')
			{
				if(check_num <= 4)
					check_index[check_num] = i;
				else
				{
					check_num = -1;
					break;
				}
				check_num++;
			}
		}
		
		if(check_index[0] == 12)
		{
			memset(sender.DataBuff,0,sizeof(sender.DataBuff));
			if(check_index[1] - 12 - 1 > UWB_COMMU_DATA_MAXLEN)   //要传递的数据大于最大限制
			{
				for(i=0;i<UWB_COMMU_DATA_MAXLEN;i++)							
					sender.DataBuff[i] = buf[13 + i];
				sender.Data_commu_len = UWB_COMMU_DATA_MAXLEN;
			}
			else
			{
				for(i=0;i<check_index[1] - 13;i++)							
					sender.DataBuff[i] = buf[13 + i];
				sender.Data_commu_len = check_index[1] - 13;
			}								
			sender.Data_commu_En = 1;
		}
		else    //出错
			Read_Flag = 0;
		
		if(Read_Flag == 1 && buf[check_index[2] - 1] == ',' && check_index[3] == length - 3) 
		{
			unsigned char temp[3] = {'0'};
			u8 temp_len = 0;
			for(i=0;i<check_index[3] - check_index[2] - 1;i++)
			{
				temp[temp_len] = buf[check_index[2] + 1 + i];
				temp_len++;
			}
			if(temp_len > 0)
			{
				switch(temp_len)
				{
					case 1:
					{
						sender.Data_commu_RevID = temp[0] - 0x30;
						break;
					}
					case 2:
					{
						sender.Data_commu_RevID = (temp[0] - 0x30)*10 + temp[1] - 0x30;
						break;
					}
					case 3:
					{
						sender.Data_commu_RevID = (temp[0] - 0x30)*100 + (temp[1] - 0x30)*10 + temp[2] - 0x30;
						break;
					}
				}
			}
		}
		else
			Read_Flag = 0;
		
		if(Read_Flag == 1) //指令正确 赋值 TODO：如果上一次没发送完会覆盖掉 可考虑使用队列缓存发送 这里只是简单实现
		{		
			memcpy(&(Uwb_commu_helper_ptr->Sender),&sender,sizeof(Uwb_commu_data_send_t));
		}
		AT_Return(usartNum, AT_MODE_DATASEND,Read_Flag);
	}
						 
}



void AT_event(void)
{
	unsigned int U1_EN=0;
	unsigned int U3_EN=0;
	if(usart1_rx_length)//串口1接收到数据
	{
		if(usart1_rx_buf[0] == 'A' && usart1_rx_buf[1] == 'T' && usart1_rx_buf[2] == '+'
			&& usart1_rx_buf[usart1_rx_length - 2] == '\r' && usart1_rx_buf[usart1_rx_length - 1] == '\n')
			U1_EN=1;
	}
	if (time3_usart1 >= (10-Flash_Usart_BaudRate)*5) 
		U1_EN = 1;	
	
	#if USART3_USE_USB == 0
	if(usart3_rx_length)//串口3接收到数据
	{
		
		if(usart3_rx_buf[0] == 'A' && usart3_rx_buf[1] == 'T' && usart3_rx_buf[2] == '+'
			&& usart3_rx_buf[usart3_rx_length - 2] == '\r' && usart3_rx_buf[usart3_rx_length - 1] == '\n')
			U3_EN = 1;
		
		if (time3_usart3 >= (10-Flash_Usart_BaudRate)*5) 
			U3_EN=1;	

	}
	#else
	if(Usb_rx_length)//USB接收到数据
	{
		if(Usb_rx_buff[0] == 'A' && Usb_rx_buff[1] == 'T' && Usb_rx_buff[2] == '+'
			&& Usb_rx_buff[Usb_rx_length - 2] == '\r' && Usb_rx_buff[Usb_rx_length - 1] == '\n')
			U3_EN = 1;
		
		if (time3_usbrx >= (10-Flash_Usart_BaudRate)*5) 
			U3_EN=1;	
	}
	#endif
	
	if (U1_EN==1)
	{
		AT_Read(usart1_rx_buf,usart1_rx_length,1);
		usart1_rx_length = 0;
		time3_usart1 = 0;
		memset(usart1_rx_buf,0,sizeof(usart1_rx_buf));
	}
	if (U3_EN==1)
	{
		#if USART3_USE_USB == 0
		AT_Read(usart3_rx_buf,usart3_rx_length,3);
		usart3_rx_length = 0;
		time3_usart3 = 0;
		memset(usart3_rx_buf,0,sizeof(usart3_rx_buf));
		#else
		AT_Read(Usb_rx_buff,Usb_rx_length,3);
		time3_usbrx = 0;
		memset(Usb_rx_buff,0,Usb_rx_length);
		Usb_rx_length = 0;
		#endif
	}
}

