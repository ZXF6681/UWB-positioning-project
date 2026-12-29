//////////////////////////////////////////////////////////////////////////////////	 
//±¾³ÌÐòÖ»¹©Ñ§Ï°Ê¹ÓÃ£¬Î´¾­×÷ÕßÐí¿É£¬²»µÃÓÃÓÚÆäËüÈÎºÎÓÃÍ¾
//ÖÐ¾°Ô°µç×Ó
//µêÆÌµØÖ·£ºhttp://shop73023976.taobao.com/?spm=2013.1.0.0.M4PqC2
//
//  ÎÄ ¼þ Ãû   : main.c
//  °æ ±¾ ºÅ   : v2.0
//  ×÷    Õß   : Evk123
//  Éú³ÉÈÕÆÚ   : 2014-0101
//  ×î½üÐÞ¸Ä   : 
//  ¹¦ÄÜÃèÊö   : 0.69´çOLED ½Ó¿ÚÑÝÊ¾Àý³Ì(STM32F103ZEÏµÁÐIIC)
//              ËµÃ÷: 
//              ----------------------------------------------------------------
//              GND   µçÔ´µØ
//              VCC   ½Ó5V»ò3.3vµçÔ´
//              SCL   ½ÓPD6£¨SCL£©
//              SDA   ½ÓPD7£¨SDA£©            
//              ----------------------------------------------------------------
//Copyright(C) ÖÐ¾°Ô°µç×Ó2014/3/16
//All rights reserved
//////////////////////////////////////////////////////////////////////////////////£

#include "oled.h"
#include "stdlib.h"
#include "stdio.h"
#include "string.h"
#include "oledfont.h"  
#include "main.h"
#include "Delay.h"

uint16_t OLED_display_time = 0;



//OLEDµÄÏÔ´æ
//´æ·Å¸ñÊ½ÈçÏÂ.
//[0]0 1 2 3 ... 127	
//[1]0 1 2 3 ... 127	
//[2]0 1 2 3 ... 127	
//[3]0 1 2 3 ... 127	
//[4]0 1 2 3 ... 127	
//[5]0 1 2 3 ... 127	
//[6]0 1 2 3 ... 127	
//[7]0 1 2 3 ... 127 			   


//ÑÓÊ±
void IIC_delay(void)
{
	u8 t=3;
	while(t--);
}


/**********************************************
//IIC Start
**********************************************/
void IIC_Start(void)
{
	OLED_SCLK_Set() ;
	OLED_SDIN_Set();
	IIC_delay();
	OLED_SDIN_Clr();
	IIC_delay();
	OLED_SCLK_Clr();
	IIC_delay();
}

/**********************************************
//IIC Stop
**********************************************/
void IIC_Stop(void)
{
	OLED_SDIN_Clr();
	OLED_SCLK_Set();
//	OLED_SCLK_Clr();
	IIC_delay();
	OLED_SDIN_Set();
	
}

void IIC_Wait_Ack(void)
{

	//GPIOB->CRH &= 0XFFF0FFFF;	//ÉèÖÃPB12ÎªÉÏÀ­ÊäÈëÄ£Ê½
	//GPIOB->CRH |= 0x00080000;
//	OLED_SDA = 1;
//	delay_us(1);
	//OLED_SCL = 1;
	//delay_us(50000);
/*	while(1)
	{
		if(!OLED_SDA)				//ÅÐ¶ÏÊÇ·ñ½ÓÊÕµ½OLED Ó¦´ðÐÅºÅ
		{
			//GPIOB->CRH &= 0XFFF0FFFF;	//ÉèÖÃPB12ÎªÍ¨ÓÃÍÆÃâÊä³öÄ£Ê½
			//GPIOB->CRH |= 0x00030000;
			return;
		}
	}
*/
	OLED_SDIN_Set();
	IIC_delay();
	OLED_SCLK_Set() ;
	IIC_delay();
	OLED_SCLK_Clr();
	IIC_delay();
}
/**********************************************
// IIC Write byte
**********************************************/

void Write_IIC_Byte(unsigned char IIC_Byte)
{
	unsigned char i;
	unsigned char m,da;
	da=IIC_Byte;
	OLED_SCLK_Clr();
	for(i=0;i<8;i++)		
	{
		m=da;
		//	OLED_SCLK_Clr();
		m=m&0x80;
		if(m==0x80)
		{
			OLED_SDIN_Set();
		}
		else 
			OLED_SDIN_Clr();
		da=da<<1;
		IIC_delay();
		OLED_SCLK_Set();
		IIC_delay();
		OLED_SCLK_Clr();
	}


}
/**********************************************
// IIC Write Command
**********************************************/
void Write_IIC_Command(unsigned char IIC_Command)
{
	IIC_Start();
	Write_IIC_Byte(0x78);            //Slave address,SA0=0
	IIC_Wait_Ack();	
	Write_IIC_Byte(0x00);			//write command
	IIC_Wait_Ack();	
	Write_IIC_Byte(IIC_Command); 
	IIC_Wait_Ack();	
	IIC_Stop();
}
/**********************************************
// IIC Write Data
**********************************************/
void Write_IIC_Data(unsigned char IIC_Data)
{
	IIC_Start();
	Write_IIC_Byte(0x78);			//D/C#=0; R/W#=0
	IIC_Wait_Ack();	
	Write_IIC_Byte(0x40);			//write data
	IIC_Wait_Ack();	
	Write_IIC_Byte(IIC_Data);
	IIC_Wait_Ack();	
	IIC_Stop();
}

void OLED_WR_Byte(unsigned dat,unsigned cmd)
{
	if(cmd)			
		Write_IIC_Data(dat);   		
	else 	
		Write_IIC_Command(dat);
}


/********************************************
// fill_Picture
********************************************/
void fill_picture(unsigned char fill_Data)
{
	unsigned char m,n;
	for(m=0;m<8;m++)
	{
		OLED_WR_Byte(0xb0+m,0);		//page0-page1
		OLED_WR_Byte(0x00,0);		//low column start address
		OLED_WR_Byte(0x10,0);		//high column start address
		for(n=0;n<128;n++)
		{
			OLED_WR_Byte(fill_Data,1);
		}
	}
}


/***********************Delay****************************************/
void Delay_50ms(unsigned int Del_50ms)
{
	unsigned int m;
	for(;Del_50ms>0;Del_50ms--)
	for(m=6245;m>0;m--);
}

void Delay_1ms(unsigned int Del_1ms)
{
	unsigned char j;
	while(Del_1ms--)
	{	
		for(j=0;j<123;j++);
	}
}

//×ø±êÉèÖÃ

void OLED_Set_Pos(unsigned char x, unsigned char y) 
{ 	
	OLED_WR_Byte(0xb0+y,OLED_CMD);
	OLED_WR_Byte(((x&0xf0)>>4)|0x10,OLED_CMD);
	OLED_WR_Byte((x&0x0f),OLED_CMD); 
}   	  
//¿ªÆôOLEDÏÔÊ¾    
void OLED_Display_On(void)
{
	OLED_WR_Byte(0X8D,OLED_CMD);  //SET DCDCÃüÁî
	OLED_WR_Byte(0X14,OLED_CMD);  //DCDC ON
	OLED_WR_Byte(0XAF,OLED_CMD);  //DISPLAY ON
}
//¹Ø±ÕOLEDÏÔÊ¾     
void OLED_Display_Off(void)
{
	OLED_WR_Byte(0X8D,OLED_CMD);  //SET DCDCÃüÁî
	OLED_WR_Byte(0X10,OLED_CMD);  //DCDC OFF
	OLED_WR_Byte(0XAE,OLED_CMD);  //DISPLAY OFF
}		   			 
//ÇåÆÁº¯Êý,ÇåÍêÆÁ,Õû¸öÆÁÄ»ÊÇºÚÉ«µÄ!ºÍÃ»µãÁÁÒ»Ñù!!!	  
void OLED_Clear(void)  
{  
	u8 i,n;		    
	for(i=0;i<8;i++)  
	{  
		OLED_WR_Byte (0xb0+i,OLED_CMD);    //ÉèÖÃÒ³µØÖ·£¨0~7£©
		OLED_WR_Byte (0x00,OLED_CMD);      //ÉèÖÃÏÔÊ¾Î»ÖÃ¡ªÁÐµÍµØÖ·
		OLED_WR_Byte (0x10,OLED_CMD);      //ÉèÖÃÏÔÊ¾Î»ÖÃ¡ªÁÐ¸ßµØÖ·   
		for(n=0;n<128;n++)
			OLED_WR_Byte(0,OLED_DATA); 
	} //¸üÐÂÏÔÊ¾
}
void OLED_On(void)  
{  
	u8 i,n;		    
	for(i=0;i<8;i++)  
	{  
		OLED_WR_Byte (0xb0+i,OLED_CMD);    //ÉèÖÃÒ³µØÖ·£¨0~7£©
		OLED_WR_Byte (0x00,OLED_CMD);      //ÉèÖÃÏÔÊ¾Î»ÖÃ¡ªÁÐµÍµØÖ·
		OLED_WR_Byte (0x10,OLED_CMD);      //ÉèÖÃÏÔÊ¾Î»ÖÃ¡ªÁÐ¸ßµØÖ·   
		for(n=0;n<128;n++)
			OLED_WR_Byte(1,OLED_DATA); 
	} //¸üÐÂÏÔÊ¾
}
//ÔÚÖ¸¶¨Î»ÖÃÏÔÊ¾Ò»¸ö×Ö·û,°üÀ¨²¿·Ö×Ö·û
//x:0~127
//y:0~63
//mode:0,·´°×ÏÔÊ¾;1,Õý³£ÏÔÊ¾				 
//size:Ñ¡Ôñ×ÖÌå 16/12 
void OLED_ShowChar(u8 x,u8 y,u8 chr,u8 Char_Size)
{      	
	unsigned char c=0,i=0;	

	c=chr-' ';//µÃµ½Æ«ÒÆºóµÄÖµ			
	if(x>Max_Column-1){x=0;y=y+2;}
	if(Char_Size ==16)
	{
		OLED_Set_Pos(x,y);	
		for(i=0;i<8;i++)
			OLED_WR_Byte(F8X16[c*16+i],OLED_DATA);
		OLED_Set_Pos(x,y+1);
		for(i=0;i<8;i++)
			OLED_WR_Byte(F8X16[c*16+i+8],OLED_DATA);
	}
	else 
	{	
		OLED_Set_Pos(x,y);
		for(i=0;i<6;i++)
			OLED_WR_Byte(F6x8[c][i],OLED_DATA);
	}
}
//m^nº¯Êý
u32 oled_pow(u8 m,u8 n)
{
	u32 result=1;	 
	while(n--)result*=m;    
	return result;
}				  
//ÏÔÊ¾2¸öÊý×Ö
//x,y :Æðµã×ø±ê	 
//len :Êý×ÖµÄÎ»Êý
//size:×ÖÌå´óÐ¡
//mode:Ä£Ê½	0,Ìî³äÄ£Ê½;1,µþ¼ÓÄ£Ê½
//num:ÊýÖµ(0~4294967295);	 		  
void OLED_ShowNum(u8 x,u8 y,u32 num,u8 len,u8 size2)
{         	
	u8 t,temp;
	u8 enshow=0;						   
	for(t=0;t<len;t++)
	{
		temp=(num/oled_pow(10,len-t-1))%10;
		if(enshow==0&&t<(len-1))
		{
			if(temp==0)
			{
				OLED_ShowChar(x+(size2/2)*t,y,' ',size2);
				continue;
			}
			else
				enshow=1; 		 	 
		}
	 	OLED_ShowChar(x+(size2/2)*t,y,temp+'0',size2); 
	}
} 
//ÏÔÊ¾Ò»¸ö×Ö·ûºÅ´®
void OLED_ShowString_normal(u8 x,u8 y,u8 *chr,u8 Char_Size)
{
	unsigned char j=0;
	while (chr[j]!='\0')
	{		
		OLED_ShowChar(x,y,chr[j],Char_Size);
		x+=8;
		if(x>120){x=0;y+=2;}
		j++;
	}
	
}
//ÏÔÊ¾ºº×Ö
void OLED_ShowCHinese(u8 x,u8 y,u8 no)
{      			    
	u8 t,adder=0;
	OLED_Set_Pos(x,y);	
	for(t=0;t<16;t++)
	{
		OLED_WR_Byte(Hzk[2*no][t],OLED_DATA);
		adder+=1;
	}	
	OLED_Set_Pos(x,y+1);	
	for(t=0;t<16;t++)
	{	
		OLED_WR_Byte(Hzk[2*no+1][t],OLED_DATA);
		adder+=1;
	}					
}
/***********¹¦ÄÜÃèÊö£ºÏÔÊ¾ÏÔÊ¾BMPÍ¼Æ¬128¡Á64ÆðÊ¼µã×ø±ê(x,y),xµÄ·¶Î§0¡«127£¬yÎªÒ³µÄ·¶Î§0¡«7*****************/
void OLED_DrawBMP(unsigned char x0, unsigned char y0,unsigned char x1, unsigned char y1,unsigned char BMP[])
{ 	
	unsigned int j=0;
	unsigned char x,y;

	if(y1%8==0) y=y1/8;      
	else y=y1/8+1;
	for(y=y0;y<y1;y++)
	{
		OLED_Set_Pos(x0,y);
		for(x=x0;x<x1;x++)
		{      
			OLED_WR_Byte(BMP[j++],OLED_DATA);	    	
		}
	}
} 

//³õÊ¼»¯SSD1306					    
void OLED_Init(void)
{ 	
  //Òý½Å¶¨ÒåÒÑÔÚport.cÖÐ³õÊ¼»¯

	OLED_RESET_Clr();
	deca_sleep(100);            //200
	OLED_RESET_Set();
	deca_sleep(50);             //È·±£¸´Î»Íê³É ²»ÑÓÊ±¿ÉÄÜµ¼ÖÂÏÔÊ¾´íÎó


	OLED_WR_Byte(0xAE,OLED_CMD);//¹Ø±ÕÏÔÊ¾
	
	OLED_WR_Byte(0x40,OLED_CMD);//---set low column address
	OLED_WR_Byte(0xB0,OLED_CMD);//---set high column address

	OLED_WR_Byte(0xC8,OLED_CMD);//-not offset

	OLED_WR_Byte(0x81,OLED_CMD);//ÉèÖÃ¶Ô±È¶È
	OLED_WR_Byte(0xff,OLED_CMD);

	OLED_WR_Byte(0xa1,OLED_CMD);//¶ÎÖØ¶¨ÏòÉèÖÃ

	OLED_WR_Byte(0xa6,OLED_CMD);//
	
	OLED_WR_Byte(0xa8,OLED_CMD);//ÉèÖÃÇý¶¯Â·Êý
	OLED_WR_Byte(0x1f,OLED_CMD);
	
	OLED_WR_Byte(0xd3,OLED_CMD);
	OLED_WR_Byte(0x00,OLED_CMD);
	
	OLED_WR_Byte(0xd5,OLED_CMD);
	OLED_WR_Byte(0xf0,OLED_CMD);
	
	OLED_WR_Byte(0xd9,OLED_CMD);
	OLED_WR_Byte(0x22,OLED_CMD);  //0x22
	
	OLED_WR_Byte(0xda,OLED_CMD);
	OLED_WR_Byte(0x02,OLED_CMD);
	
	OLED_WR_Byte(0xdb,OLED_CMD);
	OLED_WR_Byte(0x49,OLED_CMD);
	
	OLED_WR_Byte(0x8d,OLED_CMD);
	OLED_WR_Byte(0x14,OLED_CMD);
	
	OLED_Clear();
	OLED_WR_Byte(0xaf,OLED_CMD);
	OLED_Clear();

}  

///******************************************************************************
//												        ÏÔÊ¾º¯Êý
//×¢Òâ£¬ÏÔÊ¾Ì«¶àÓ°ÏìÊý¾ÝË¢ÐÂ 
//*******************************************************************************/
void OLED_display(void)
{	
	switch(Flash_Device_Mode)
	{
		case 0:  //±êÇ©
		{															
			char a[4]="ID=";	
			char b[4];			
			char show_buf[23] = {'0'};		
			OLED_ShowString(0,0,"MODE:TAG",7);
			sprintf(b, "%d", Flash_Device_ID&0x00FF);
			strcpy(show_buf,a); 
			strcat(show_buf,b); 
			if(Flash_Ranging_Mode == 0)
				strcat(show_buf," Twr:DS");
			else if(Flash_Ranging_Mode == 1)
				strcat(show_buf," Twr:HDS");
		
			OLED_ShowString(0,1,show_buf,7);	
			break;
		}	
			
			
		case 1:  //´Î»ùÕ¾
		{								
			
			char a[7]="ANCID:";	
			char b[2] = {'0'};		
			char show_buf[20];		
//					sprintf(b, "%d", (Flash_Device_ID>>8)&0xFF);
			OLED_ShowString(0,0,"MODE:SUB-ANCHOR",7);
			b[0] = 66 + (Flash_Device_ID>>8)&0xFF;   //ASCIIÂë´óÐ´B¿ªÊ¼
		
			strcpy(show_buf,a); 
			strcat(show_buf,b);	
			if(Flash_Ranging_Mode == 0)
				strcat(show_buf," Twr:DS");
			else if(Flash_Ranging_Mode == 1)
				strcat(show_buf," Twr:HDS");

			OLED_ShowString(0,1,show_buf,7);
			break;
		}						
		
		
		case 2:  //Ö÷»ùÕ¾
		{								  				
			char show_buf[20]="";				
			OLED_ShowString(0,0,"MODE:MAJ-ANCHOR",7);
			strcpy(show_buf,"AncID:A");
			if(Flash_Ranging_Mode == 0)
				strcat(show_buf," Twr:DS");
			else if(Flash_Ranging_Mode == 1)
				strcat(show_buf," Twr:HDS");
			OLED_ShowString(0,1,show_buf,7);	
			break;						
		}
 }			
					
}
/******************************************************************************
												        ÏÔÊ¾º¯Êý
×¢Òâ£¬ÏÔÊ¾Ì«¶àÓ°ÏìÊý¾ÝË¢ÐÂ 
*******************************************************************************/
void OLED_display_data(uint32_t dist,int16_t X,int16_t Y,int16_t Z,uint16_t MODE)
{
	#if (MODULE_USE == MODULE_PG17)
	return;  //PG1.7ÎÞÆÁÄ»
	#endif		
	if(MODE==0)  //Î´ÅäÖÃ¶¨Î»Ä£Ê½
	{			
//				char show_buf[18]="";		 
//				OLED_ShowString(0,2,show_buf,7);
		return;
	}
	if(MODE==1)  //²â¾àÄ£Ê½
	{				
		char a[6]="DIST=";	
		char b[11];		  				
		char c[3]="cm";		
		char show_buf[20]="";	
		sprintf(b, "%d", dist);
		strcpy(show_buf,a); 
		strcat(show_buf,b); 
		strcat(show_buf,c); 
		OLED_ShowString(0,2,show_buf,7);	
		
	//	OLED_ShowString(0,3,"www.gzlwkj.com",7);		
	}
	if(MODE==2)//¶þÎ¬¶¨Î»Ä£Ê½
	{

		char a[3]="X=";	
		char b[6] = {'0'};		  				
		char c[4]="cm ";					
		char d[3]="Y=";	
		char e[6] = {'0'};		  											
		char show_buf[26]="";				
		sprintf(b, "%d", X);				
		strcpy(show_buf,a); 
		strcat(show_buf,b); 
		strcat(show_buf,c); 				
		sprintf(e, "%d", Y);	
		strcat(show_buf,d); 
		strcat(show_buf,e); 
		strcat(show_buf,c); 
		OLED_ShowString(0,2,show_buf,7);

	}
	else if(MODE==3)//ÈýÎ¬¶¨Î»Ä£Ê½
	{
		char a[3]="X=";	
		char b[6]={'0'};		  				
		char c[4]="cm ";					
		char d[3]="Y=";	
		char e[6]={'0'};		  				
		char g[3]="Z=";
		char h[6]={'0'};		  										
		char show_buf1[26]="";
		char show_buf2[13]="";					
		sprintf(b, "%d", X);				
		strcpy(show_buf1,a); 
		strcat(show_buf1,b); 
		strcat(show_buf1,c); 				
		sprintf(e, "%d", Y);	
		strcat(show_buf1,d); 
		strcat(show_buf1,e); 
		strcat(show_buf1,c); 
		sprintf(h, "%d", Z);	
		strcpy(show_buf2,g); 
		strcat(show_buf2,h); 
		strcat(show_buf2,c);
		OLED_ShowString(0,2,show_buf1,7);
		OLED_ShowString(0,3,show_buf2,7);

	}
}


