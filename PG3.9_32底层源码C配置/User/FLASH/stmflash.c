#include <string.h>
#include <stdio.h>

#include "stmflash.h"

#include "port.h"
#include "usart.h"
#include "main.h"
//#include "modbus.h"
#include "Delay.h"


//从指定地址开始写入指定长度的数据
//WriteAddr:起始地址(此地址必须为2的倍数!!)
//pBuffer:数据指针
//NumToWrite:半字(16位)数(就是要写入的16位数据的个数.)
#if STM32_FLASH_SIZE<256
#define STM_SECTOR_SIZE 1024 //字节
#else 
#define STM_SECTOR_SIZE	2048
#endif		 
uint16_t Flash_Halfword_buf[STM_SECTOR_SIZE/2];//最多是2K字节
uint8_t Flash_byte_buf[STM_SECTOR_SIZE];//最多是2K字节

#define FLASH_SAVE_ADDR  0x0801F800 		    //设置FLASH 保存地址(必须为偶数，且其值要大于本代码所占用FLASH的大小+0X08000000) 第126页
#define FLASH_APP_SIZE   115	 			  	//数组长度
uint16_t app_save[FLASH_APP_SIZE];				//FLASH整数缓存

//////////////////////////////////////////////////////////////////////////////////

//解锁STM32的FLASH
void STMFLASH_Unlock(void)
{
  FLASH->KEYR=FLASH_KEY1;//写入解锁序列.
  FLASH->KEYR=FLASH_KEY2;
}
//flash上锁
void STMFLASH_Lock(void)
{
  FLASH->CR|=1<<7;//上锁
}
//得到FLASH状态
uint8_t STMFLASH_GetStatus(void)
{	
	uint32_t res;		
	res=FLASH->SR; 
	if(res&(1<<0))return 1;		    //忙
	else if(res&(1<<2))return 2;	//编程错误
	else if(res&(1<<4))return 3;	//写保护错误
	return 0;						//操作完成
}
//等待操作完成
//time:要延时的长短
//返回值:状态.
uint8_t STMFLASH_WaitDone(uint16_t time)
{
	uint8_t res;
	do
	{
		res=STMFLASH_GetStatus();
		if(res!=1)break;//非忙,无需等待了,直接退出.
		Delay_us(1);
		time--;
	 }while(time);
	 if(time==0)res=0xff;//TIMEOUT
	 return res;
}
//擦除页
//paddr:页地址
//返回值:执行情况
uint8_t STMFLASH_ErasePage(uint32_t paddr)
{
	uint8_t res=0;
	res=STMFLASH_WaitDone(0X5FFF);//等待上次操作结束,>20ms    
	if(res==0)
	{ 
		FLASH->CR|=1<<1;//页擦除
		FLASH->AR=paddr;//设置页地址 
		FLASH->CR|=1<<6;//开始擦除		  
		res=STMFLASH_WaitDone(0X5FFF);//等待操作结束,>20ms  
		if(res!=1)//非忙
		{
			FLASH->CR&=~(1<<1);//清除页擦除标志.
		}
	}
	return res;
}
//在FLASH指定地址写入半字
//faddr:指定地址(此地址必须为2的倍数!!)
//dat:要写入的数据
//返回值:写入的情况
uint8_t STMFLASH_WriteHalfWord(uint32_t faddr, uint16_t dat)
{
	uint8_t res;	   	    
	res=STMFLASH_WaitDone(0XFF);	 
	if(res==0)//OK
	{
		FLASH->CR|=1<<0;//编程使能
		*(vu16*)faddr=dat;//写入数据
		res=STMFLASH_WaitDone(0XFF);//等待操作完成
		if(res!=1)//操作成功
		{
			FLASH->CR&=~(1<<0);//清除PG位.
		}
	} 
	return res;
} 

//在FLASH指定地址写入字节
//faddr:指定地址(此地址必须为2的倍数!!)
//dat:要写入的数据
//返回值:写入的情况
uint8_t STMFLASH_WriteByte(uint32_t faddr, uint8_t dat)
{
	uint8_t res;	   	    
	res=STMFLASH_WaitDone(0XFF);	 
	if(res==0)//OK
	{
		FLASH->CR|=1<<0;//编程使能
		*(vu8*)faddr=dat;//写入数据
		res=STMFLASH_WaitDone(0XFF);//等待操作完成
		if(res!=1)//操作成功
		{
			FLASH->CR&=~(1<<0);//清除PG位.
		}
	} 
	return res;
} 

//读取指定地址的半字(16位数据) 
//faddr:读地址 
//返回值:对应数据.
uint16_t STMFLASH_ReadHalfWord(uint32_t faddr)
{
	return *(vu16*)faddr; 
}

//读取指定地址的字节(8位数据) 
//faddr:读地址 
//返回值:对应数据.
uint8_t STMFLASH_ReadByte(uint32_t faddr)
{
	return *(vu8*)faddr; 
}

#if STM32_FLASH_WREN	//如果使能了写   
//不检查的写入
//WriteAddr:起始地址
//pBuffer:数据指针
//NumToWrite:半字(16位)数   
void STMFLASH_Write_NoCheck(uint32_t WriteAddr,uint16_t *pBuffer,uint16_t NumToWrite)   
{ 			 		 
	uint16_t i;
	for(i=0;i<NumToWrite;i++)
	{
		STMFLASH_WriteHalfWord(WriteAddr,pBuffer[i]);
		WriteAddr+=2;//地址增加2.
	}  
} 

void STMFLASH_Write_NoCheck_Byte(uint32_t WriteAddr,uint8_t *pBuffer,uint16_t NumToWrite)   
{ 			 		 
	uint16_t i;
	for(i=0;i<NumToWrite;i++)
	{
		STMFLASH_WriteByte(WriteAddr,pBuffer[i]);
		WriteAddr++;//地址增加1.
	}  
} 

void STMFLASH_HalfwordsWrite(uint32_t WriteAddr,uint16_t *pBuffer,uint16_t NumToWrite)	
{
	uint32_t secpos;	   //扇区地址
	uint16_t secoff;	   //扇区内偏移地址(16位字计算)
	uint16_t secremain; //扇区内剩余地址(16位字计算)	   
 	uint16_t i;    
	uint32_t offaddr;   //去掉0X08000000后的地址
	if(WriteAddr<STM32_FLASH_BASE||(WriteAddr>=(STM32_FLASH_BASE+1024*STM32_FLASH_SIZE)))return;//非法地址
	STMFLASH_Unlock();						//解锁
	offaddr=WriteAddr-STM32_FLASH_BASE;		//实际偏移地址.
	secpos=offaddr/STM_SECTOR_SIZE;			//扇区地址  0~127 for STM32F103RBT6
	secoff=(offaddr%STM_SECTOR_SIZE)/2;		//在扇区内的偏移(2个字节为基本单位.)
	secremain=STM_SECTOR_SIZE/2-secoff;		//扇区剩余空间大小   
	if(NumToWrite<=secremain)secremain=NumToWrite;//不大于该扇区范围
	while(1) 
	{	
		STMFLASH_HalfwordsRead(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE,Flash_Halfword_buf,STM_SECTOR_SIZE/2);//读出整个扇区的内容
		for(i=0;i<secremain;i++)//校验数据
		{
			if(Flash_Halfword_buf[secoff+i]!=0XFFFF)break;//需要擦除  	  
		}
		if(i<secremain)//需要擦除
		{
			STMFLASH_ErasePage(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE);//擦除这个扇区
			for(i=0;i<secremain;i++)//复制
			{
				Flash_Halfword_buf[i+secoff]=pBuffer[i];	  
			}
			STMFLASH_Write_NoCheck(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE,Flash_Halfword_buf,STM_SECTOR_SIZE/2);//写入整个扇区  
		}
		else 
			STMFLASH_Write_NoCheck(WriteAddr,pBuffer,secremain);//写已经擦除了的,直接写入扇区剩余区间. 				   
		if(NumToWrite==secremain)break;//写入结束了
		else//写入未结束
		{
			secpos++;				//扇区地址增1
			secoff=0;				//偏移位置为0 	 
		   	pBuffer+=secremain;  	//指针偏移
			WriteAddr+=secremain*2;	//写地址偏移(16位数据地址,需要*2)	   
		   	NumToWrite-=secremain;	//字节(16位)数递减
			if(NumToWrite>(STM_SECTOR_SIZE/2))secremain=STM_SECTOR_SIZE/2;//下一个扇区还是写不完
			else secremain=NumToWrite;//下一个扇区可以写完了
		}	 
	};	
	STMFLASH_Lock();//上锁
}

void STMFLASH_BytesWrite(uint32_t WriteAddr,uint8_t *pBuffer,uint16_t NumToWrite)	
{
  
	uint32_t secpos;	   //扇区地址
	uint16_t secoff;	   //扇区内偏移地址(8位字节计算)
	uint16_t secremain; //扇区内剩余地址(8位字节计算)	   
 	uint16_t i;    
	uint32_t offaddr;   //去掉0X08000000后的地址
	if(WriteAddr<STM32_FLASH_BASE||(WriteAddr>=(STM32_FLASH_BASE+1024*STM32_FLASH_SIZE)))return;//非法地址
	STMFLASH_Unlock();						//解锁
	offaddr=WriteAddr-STM32_FLASH_BASE;		//实际偏移地址.
	secpos=offaddr / STM_SECTOR_SIZE;			//扇区地址  0~127 for STM32F103RBT6
	secoff=offaddr % STM_SECTOR_SIZE;		//在扇区内的偏移(1个字节为基本单位.)
	secremain=STM_SECTOR_SIZE-secoff;		//扇区剩余空间大小   
	if(NumToWrite<=secremain)secremain=NumToWrite;//不大于该扇区范围
	while(1) 
	{	
		STMFLASH_BytesRead(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE,Flash_byte_buf,STM_SECTOR_SIZE);//读出整个扇区的内容
		for(i=0;i<secremain;i++)//校验数据
		{
			if(Flash_byte_buf[secoff+i]!=0XFF)
				break;//需要擦除  	  
		}
		if(i<secremain)//需要擦除
		{
			STMFLASH_ErasePage(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE);//擦除这个扇区
			for(i=0;i<secremain;i++)//复制
			{
				Flash_byte_buf[i+secoff]=pBuffer[i];	  
			}
			STMFLASH_Write_NoCheck_Byte(secpos*STM_SECTOR_SIZE+STM32_FLASH_BASE,Flash_byte_buf,STM_SECTOR_SIZE/2);//写入整个扇区  
		}
		else 
			STMFLASH_Write_NoCheck_Byte(WriteAddr,pBuffer,secremain);//写已经擦除了的,直接写入扇区剩余区间. 
		
		if(NumToWrite==secremain)
			break;//写入结束了
		else//写入未结束
		{
			secpos++;				//扇区地址增1
			secoff=0;				//偏移位置为0 	 
			pBuffer+=secremain;  	//指针偏移
			WriteAddr+=secremain;	//写地址偏移	   
			NumToWrite-=secremain;	//字节数递减
			if(NumToWrite>STM_SECTOR_SIZE)
				secremain=STM_SECTOR_SIZE;//下一个扇区还是写不完
			else 
				secremain=NumToWrite;//下一个扇区可以写完了
		}	 
	};	
	STMFLASH_Lock();//上锁
}


#endif

//从指定地址开始读出指定长度的数据
//ReadAddr:起始地址
//pBuffer:数据指针
//NumToWrite:半字(16位)数
void STMFLASH_HalfwordsRead(uint32_t ReadAddr,uint16_t *pBuffer,uint16_t NumToRead)   	
{
	uint16_t i;
	for(i=0;i<NumToRead;i++)
	{
	
		pBuffer[i]=STMFLASH_ReadHalfWord(ReadAddr);//读取2个字节.
		ReadAddr+=2;//偏移2个字节.	
	}
}

void STMFLASH_BytesRead(uint32_t ReadAddr,uint8_t *pBuffer,uint16_t NumToRead)   	
{
	uint16_t i;
	for(i=0;i<NumToRead;i++)
	{
		pBuffer[i]=STMFLASH_ReadByte(ReadAddr);//读取1个字节.
		ReadAddr++;//偏移1个字节.	
	}
}



void FLASH_write(void)
{
	uint16_t q;
	uint8_t temp;
	app_save[0]=Flash_Usart_BaudRate;
	app_save[1]=Flash_Modbus_ADDR;   //Modbus ID号 
	app_save[2]=((uint16_t)Flash_Ranging_Mode << 8 & 0xFF00) | Flash_structure_Mode;  //0：测距模式  1:二维定位模式 2：三维定位模式
	if(Calculate_EN >= 5 && Calculate_EN <= 9)  //代表上电自动工作模式才保存
	{		
		temp = Calculate_EN == 9 ? 0 : Calculate_EN;
		Calculate_EN = Last_Caluculate_EN;  //下次上电才生效 保持本次的状态位不变
	}
	else
	{
		if((app_save[3] & 0x00FF) >= 5 && (app_save[3] & 0x00FF) <= 8)
			temp = app_save[3] & 0x00FF;
		else
			temp = Calculate_EN;
	}
		
	app_save[3]=((uint16_t)Flash_Device_Mode << 8 & 0xFF00) | temp; 
	app_save[4]=Flash_Device_ID;
	app_save[5]=((uint16_t)FLASH_Channel << 8 & 0xFF00) | FLASH_Data_rat;              //空中传输速率   空中信道       
	app_save[6]=FLASH_KALMAN_Q;       	    //卡尔曼滤波-Q
	app_save[7]=FLASH_KALMAN_R;					    //卡尔曼滤波-R
	app_save[8]=FLASH_ANT_DLY;           //接收延时
	app_save[9]=0;
	app_save[10]=Calculate_Anc;

	for(q = 0;q < ANCHOR_LIST_COUNT; q++)  //输入基站位置坐标
	{
		Anchor_t *a = &Anchor_List[q];
		app_save[11 + q * 3] = a -> x;
		app_save[12 + q * 3] = a -> y;
		app_save[13 + q * 3] = a -> z;		
	}
		
	app_save[59] = ((FLASH_CAL_xyz_En<<8)&0xFF00)|Flash_TAG_NUM ;      //标签数量
	
	for(q=0;q<TAG_SAVE_MAX_NUM/2;q++)
	{
		app_save[60+q]=((Flash_TAG_BUF[2*q+1]<<8)&0xFF00)|Flash_TAG_BUF[2*q];
	}
	
	app_save[110] = Tag_outputConfig.output_en << 8 | Tag_outputConfig.output_format;
	app_save[111] = Tag_outputConfig.ouput_protocal << 8 | Anchor_OutputProtocal;
	app_save[112] = FLASH_is_use_uwb_trim << 8 | FLASH_uwb_trim;
	
	app_save[FLASH_APP_SIZE - 1]=Flash_FLAG;
	STMFLASH_HalfwordsWrite(FLASH_SAVE_ADDR,(uint16_t*)app_save,FLASH_APP_SIZE);
}


/****************************************************
对FLASH进行参数读取操作
****************************************************/
void FLASH_read(void)
{
	uint16_t o,q;
	STMFLASH_HalfwordsRead(FLASH_SAVE_ADDR,(uint16_t*)app_save,FLASH_APP_SIZE);

	Flash_Usart_BaudRate=app_save[0];
	Flash_Modbus_ADDR=app_save[1];
	Flash_Ranging_Mode = app_save[2] >> 8;
	Flash_structure_Mode=app_save[2] & 0x00FF;
	Flash_Device_Mode=app_save[3] >> 8;	
	Calculate_EN = app_save[3] & 0x00FF;
	if(Calculate_EN >= 0 && Calculate_EN <= 4)
		Calculate_EN = 0;
	Flash_Device_ID=app_save[4];
	FLASH_Channel=app_save[5] >> 8;              //空中信道
	FLASH_Data_rat=app_save[5] & 0x00FF;             //空中传输速率     
	FLASH_KALMAN_Q=app_save[6];       	    //卡尔曼滤波-Q
	FLASH_KALMAN_R=app_save[7];					    //卡尔曼滤波-R
	FLASH_ANT_DLY=app_save[8];           //接收延时
	//app_save[9]留空
	Calculate_Anc=app_save[10];

	for(q = 0; q < ANCHOR_LIST_COUNT; q++)
	{
		Anchor_t *a = &Anchor_List[q];
		if(q == 0)			
			a -> en = 1;   //主基站默认使能			
		else
		{
			if((Calculate_Anc >> q) & 0x01)
				a->en = 1;
			else
				a->en = 0;					
		}
		a -> x = app_save[q * 3 + 11];			 
		a -> y = app_save[q * 3 + 12];
		a -> z = app_save[q * 3 + 13];					
	}

	FLASH_CAL_xyz_En = app_save[59] >> 8 & 0x00FF;
	Flash_TAG_NUM = app_save[59] & 0x00FF;       //标签数量

	
	for(q=0;q<TAG_SAVE_MAX_NUM/2;q++)
	{
		Flash_TAG_BUF[2*q+1]=(app_save[60+q]>>8)&0xFF;
		Flash_TAG_BUF[2*q]=app_save[60+q]&0xFF;
	}

	Tag_outputConfig.output_en = app_save[110] >> 8;
	Tag_outputConfig.output_format = app_save[110] & 0x00FF;
	Tag_outputConfig.ouput_protocal = app_save[111] >> 8;
	Anchor_OutputProtocal = app_save[111] & 0x00FF;
	FLASH_is_use_uwb_trim = app_save[112] >> 8;
	FLASH_uwb_trim = app_save[112] & 0x00FF;
	
	Flash_FLAG=app_save[FLASH_APP_SIZE - 1];

	if(Flash_FLAG!=0xab) 
	{
		Flash_FLAG=0xab;
		//若程序烧写新固件以下为默认设置
		Flash_Usart_BaudRate=0x0007;
		Flash_Modbus_ADDR=0x0001;
		Flash_Device_Mode=0x0000;
		Flash_Device_ID=0x0000;
		Flash_structure_Mode=0x0000;

		Flash_Ranging_Mode=1;         //测距方式
		FLASH_Channel=0;              //空中信道
		FLASH_Data_rat=1;             //空中传输速率
		FLASH_CAL_xyz_En = 1;         //由硬件解算		

		if(MODULE_USE == MODULE_PG23)
			FLASH_ANT_DLY = 32770;		
		else if(MODULE_USE == MODULE_PG39)
		{
			FLASH_ANT_DLY = 32850;	
		}
		
		FLASH_KALMAN_Q=3;       	    //卡尔曼滤波-Q
		FLASH_KALMAN_R=10;					    //卡尔曼滤波-R
		Flash_TAG_NUM=1;              //标签数量

		Calculate_Anc = 1;
		for(q = 0; q < ANCHOR_LIST_COUNT; q++)
		{
			Anchor_t *a = &Anchor_List[q];
			if(q == 0)					
				a -> en = 1;   //主基站默认使能
			else				
				a -> en = 0;
			a -> x = 0;			 
			a -> y = 0;
			a -> z = 0;	
			a -> dist = 0;
		}
		 
		for(q=0;q<TAG_SAVE_MAX_NUM;q++)
		{
			Flash_TAG_BUF[q]=0x0000;
		}
		
		Tag_outputConfig.output_en = 1;
		Tag_outputConfig.output_format = TAG_OUTPUT_DIST;
		Tag_outputConfig.ouput_protocal = 1;
		Anchor_OutputProtocal = ANC_OUTPUT_RTLS | ANC_OUTPUT_DIST;
		FLASH_is_use_uwb_trim = 0;
		FLASH_uwb_trim = 0x10;
		FLASH_write();
	}	
}


