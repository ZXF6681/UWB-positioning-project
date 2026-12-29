
 /*! ----------------------------------------------------------------------------
 *stm32F103 DWM3000
 * @author 广州联网科技有限公司
 */
 
 /*
   2022/6/15 v5.3
   可支持DW3000，同步PG系统5.3版本推出
*/
 
/*
   2022/7/1 v5.3
   加入新的测距模式 可实现自动上电定位
   修改了标签OLED显示方式
*/

/*
   2022/11/29 v5.3
   加入对PG3.9的支持     
*/

/*
   2023/5/26 v5.8
   修复3.9通道9通信不了问题 原因：使用通道9的话，官方api有一个尝试的次数需要增加才能初始化成功
   新增自动标定功能 实现基站相互测距
   twr算法增加对异常值判断
   优化数据透传的实现
   定位算法加入对异常值或不符合条件基站的排除，减少对泰勒收敛的影响
*/

/*
   2024/6/18 v6.6
   新增CIR检测功能
   修改数据透传实现方式和最大传输内容限制
   整合远程配置功能 可配置手环工牌标签
   修改默认以串口3输出
   修复已知bug
*/

/*
   2025/3/11 v6.6
   匹配硬件加入模拟usb功能
*/

/*
   2025/6/9 v6.6
   增加gd32的usb库支持
   主基站定位结果输出不判断当前通信串口，两个串口都直接输出
   修复已知bug
*/

/*
   2025/8/29 v6.8
   新增频偏设置功能
   新增硬件测试模式 连续帧连续波模式
   支持C款跟D款手环测距 在远程配置功能下进行对手环的时间对时
   新增C款跟D款手环心率血氧上报显示
*/

#include "main.h" 
#include <string.h>
#include <stdio.h>
#include "port.h"
#include "Delay.h"
#include "spi.h"
#include "oled.h"
#include "Twr.h"
#include "stmflash.h"
#include "modbus.h"
#include "HDS-TWR.h"
#include "DS-TWR.h"
#include "AT.h"
#include "App_Range.h"
#include "App_cir.h"



/******************************************************************************
								内存FLASH区数据
*******************************************************************************/
uint16_t   Flash_Usart_BaudRate;       //设备串口通讯波特率 0：4800  1：9600 2：14400 3：19200 4：38400 5：56000 6：57600 7：115200  8：128000 9：256000
uint16_t   Flash_Modbus_ADDR;        	//Modbus ID号 
uint16_t   Flash_structure_Mode;     	//0:测距模式 1:二维模式 2：三维模式
uint16_t   Flash_Ranging_Mode;         //测距模式   0：DS-TWR 1：高性能TWR
uint16_t   Flash_Device_Mode;       		//设备模式 0：标签 1：次基站 2：主基站
uint16_t   Flash_Device_ID;        	  //高8位为次基站ID，范围0~14  低8位为标签ID 0~99    （程序内部 标签ID为0~247  次基站ID为240~254  主基站ID为255）

uint16_t 	 Flash_TAG_NUM;					    //测量标签ID数量
uint8_t 	 Flash_TAG_BUF[100];         //标签ID列表

uint16_t   Flash_FLAG;	 								//标志位
uint16_t   FLASH_Channel;              //空中信道
uint16_t   FLASH_Data_rat;             //空中传输速率     
uint16_t   FLASH_ANT_DLY;              //接收延时
uint16_t   FLASH_KALMAN_Q;       	    //卡尔曼滤波-Q
uint16_t   FLASH_KALMAN_R;					    //卡尔曼滤波-R
uint8_t    FLASH_CAL_xyz_En;           //定位解算使能
uint8_t    FLASH_is_use_uwb_trim;      //是否使用uwb频偏参数
uint8_t    FLASH_uwb_trim;             //uwb频偏参数 0-0x3F
Anchor_t Anchor_List[ANCHOR_LIST_COUNT];            //基站位置列表
/******************************************************************************
														 计算使用变量
*******************************************************************************/
uint16_t   Calculate_EN;       		   	//测量使能
uint16_t Last_Caluculate_EN;      //上次记录的测量使能
uint32_t		Calculate_FLAG;					  	//测量状态标志
//uint16_t		Calculate_TAG_ID;				  	//测量执行的标签ID
//uint16_t		Calculate_TAG_X;				  	//测量标签的X值
//uint16_t		Calculate_TAG_Y;					  //测量标签的Y值
//uint16_t		Calculate_TAG_Z;     			  //测量标签的Z值
//uint16_t		Calculate_Station_TAG[8];   //测量标签的距离
uint16_t   Calculate_KEY_NUM_FLAG=0;   //按键扫描过程的计次标志位
uint16_t   Calculate_Anc = 1;         //基站使能情况字节 1位为1代表使能 一个位代表基站使能定位 主基站必定使能 例如0F 代表主基站和次基站BCD使能 

/******************************************************************************
								系统流程自定义
*******************************************************************************/

uint32_t MODBUS_BaudRate[10]={4800,9600,14400,19200,38400,56000,57600,115200,128000,256000};    //波特率列表
uint32_t AIR_Chan[2]={5,9};            //空中信道
uint8_t  DataRate[2]={DWT_BR_850K,DWT_BR_6M8};            //空中速率
//int16_t SYS_dis_buf_t[7];              	//主基站获取到的距离数据缓存区
//uint16_t TAG_ID=0;   						          	//测距标签ID
uint16_t ERROR_FLAG;  						              //测距错误计算次数标志位，达到一定次数跳出
uint16_t ERROR_MAX=0;                          //看门错误及时最大值
//uint16_t LED_FLAG=0;     		            //系统指示灯记录标志位

uint16_t KEY_FLAG=0;     		              //系统按键记录标志位
uint16_t time_key_flag = 0;                    //按键计时器
uint8_t Config_Mode = 0;                       //按键配置模式 1进入了配置模式 0工作模式

uint16_t DWM3000_SET_DATA[8];                  //DWM1000监测配置参数是否被改变的缓存数组
uint8_t HasInit = 0;

uint8_t Print_En = 1;                          //Print数据使能 0不使能 1使能
uint8_t Print_Mode = 0;                        //Print的数据 0都输出 1只输出测距 2只输出定位

uint8_t time_flag = 0;                         //定时器定时
uint8_t range_time = 0;                         //定时器定时

uint16_t Ant_tx_delay;                    //发送天线延时
uint16_t Ant_rx_delay;                    //接收天线延时

Tag_output_config_t Tag_outputConfig;     //标签串口输出协议
uint8_t Anchor_OutputProtocal;            //基站串口输出协议

uint8_t RF_test_En;				//硬件测试使能
uint8_t RF_test_mode;			//测试频谱的模式

uint16_t LED_FLAG = 0;
int Work_Mode = 1;  //0标签 1基站

uint8_t Module_chip = 0;

Uwb_commu_data_t Uwb_commu_helper;   //数据透传操作结构体
Uwb_commu_data_t* const Uwb_commu_helper_ptr = &Uwb_commu_helper; //提出指针用于调用数据透传结构体

Anc_range_cfg_t Range_cfg;
Anc_range_cfg_t * const Range_cfg_ptr = &Range_cfg;



void KEY_SCAN(void);
void DWM3000_check(void);
void DWM3000_Init(void);
void Dw3000_Rf_Handle(void);

/******************************************************************************
							按键检测函数
*******************************************************************************/
void KEY_SCAN(void)
{

	if(Config_Mode == 1)                            //进入配置模式了
	{
		if(Read_KEY_MODE()==0 && Read_KEY_SET()==0)  //两个一起按 无效
		{
			time_key_flag = 0;
			if(LED_FLAG > 5000)
			{
				LED_TOGGLE();
				LED_FLAG=0;
			}
			else 
				LED_FLAG++;
			return;
		}
		 
		 
		if(Read_KEY_MODE()==0&&KEY_FLAG==1)          //MODE按键按下
		{
			Flash_Device_Mode++;
			if(Flash_Device_Mode==3)
			{
				Flash_Device_Mode=0;
			}

			OLED_Clear(); 
			OLED_display();
			KEY_FLAG=0;
			time_key_flag = 0;
		}
		if(Read_KEY_SET()==0)//SET按键按下
		{
			Calculate_KEY_NUM_FLAG++;
			switch(Flash_Device_Mode)
			{
				case 0:  //标签
				{			
					u16 ID=Flash_Device_ID&0x00FF;
					if(KEY_FLAG==1) ID++;  //非重复按键
					if(Calculate_KEY_NUM_FLAG>10)//检测为长按状态
					{
						ID=0;
					}
					if(ID>99) ID=0;
					Flash_Device_ID=((Flash_Device_ID&0xFF00)|ID);
					break;					
				}	
				

				case 1:  //次基站
				{								
					u16 ID=(Flash_Device_ID>>8)&0x00FF;
					if(KEY_FLAG==1) ID++;   //非重复按键
					if(Calculate_KEY_NUM_FLAG>10)//检测为长按状态
					{
						ID=0;
					}
					if(ID > ANCHOR_LIST_COUNT - 2) ID=0;
					Flash_Device_ID=((Flash_Device_ID&0x00FF)|((ID<<8)&0xFF00));
					break;					
				}						


				case 2:  //主基站
				{

				}
			}			

			OLED_Clear(); 
			OLED_display();
			KEY_FLAG=0;
			time_key_flag = 0;
		}
		 
		 
		if(Read_KEY_MODE()==1&&Read_KEY_SET()==1)//按键没被按下就标志位归零
		{
			KEY_FLAG=1;
			Calculate_KEY_NUM_FLAG=0;
		}

		if(LED_FLAG > 5000)
		{
			LED_TOGGLE();
			LED_FLAG=0;
		}
		else 
			LED_FLAG++;

		if(time_key_flag > 7500)                 //退出配置模式
		{
			FLASH_write();                         //配置写入Flash
			Config_Mode = 0;
			time_key_flag = 0;
			LED_OFF();
			__set_FAULTMASK(1);                    //配置完成后软件重启
			NVIC_SystemReset();			 
		}
	}
	else                                              //还没进入配置模式
	{
		if(Read_KEY_MODE()==0 && Read_KEY_SET()==0)    //如果两个按键一起按
		{
			if(time_key_flag > 1250)
			{
				Config_Mode = 1;
				time_key_flag = 0;
				LED_ON();
			}
		}
		else
			time_key_flag = 0;
	}
	
}

/******************************************************************************
						 硬件测试模式
*******************************************************************************/
void Dw3000_Continuous_frame(uint8_t chan)
{
	uint8 msg[5]= "DECA";
	int temp = 0;
	spi_set_rate_low();//降低SPI频率
	 /* Activate continuous frame mode. */
    /* Once configured, continuous frame must be started like a normal transmission. */
    dwt_configcontinuousframemode(0x3CF00, chan);
	spi_set_rate_high();
	dwt_writetxdata(5, (uint8 *) msg, 0) ;
	dwt_writetxfctrl(5, 0, 0);
	dwt_starttx(DWT_START_TX_IMMEDIATE);
}

void Dw3000_Continuous_wave(uint8_t chan)
{
	spi_set_rate_low();//降低SPI频率
	dwt_configcwmode(chan);
	spi_set_rate_high();
}

void Dw3000_Rf_Handle(void)
{
	switch(RF_test_mode)
	{
		case 0:	//测量连续帧
			Dw3000_Continuous_frame(AIR_Chan[FLASH_Channel]);
			break;
		case 1:	//测量连续波
			Dw3000_Continuous_wave(AIR_Chan[FLASH_Channel]);
			break;
		default:
			break;
	}
}

/******************************************************************************
												         检测DWM1000配置参数是否被改变
*******************************************************************************/
void DWM3000_check(void)
{
	u8 DWM3000_SET_EN=0;
	if(DWM3000_SET_DATA[0]!=FLASH_Channel)//检查空中信道是否被改变
	{
		DWM3000_SET_DATA[0]=FLASH_Channel;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[1]!=FLASH_Data_rat)//检查空中速率是否被改变
	{
		DWM3000_SET_DATA[1]=FLASH_Data_rat;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[2]!=FLASH_ANT_DLY)//检查天线延时是否被改变
	{
		DWM3000_SET_DATA[2]=FLASH_ANT_DLY;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[3]!=Flash_Device_Mode)//检查模块角色是否被改变
	{
		DWM3000_SET_DATA[3]=Flash_Device_Mode;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[4]!=Flash_structure_Mode)//检查模块定位模式是否被改变
	{
		DWM3000_SET_DATA[4]=Flash_structure_Mode;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[5]!=Flash_Device_ID)//检查模块定位模式是否被改变
	{
		DWM3000_SET_DATA[5]=Flash_Device_ID;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[6]!= (FLASH_is_use_uwb_trim << 8 | FLASH_uwb_trim))
	{
		DWM3000_SET_DATA[6]= FLASH_is_use_uwb_trim << 8 | FLASH_uwb_trim;
		DWM3000_SET_EN=1;
	}
	if(DWM3000_SET_DATA[7]!=RF_test_En)
	{
		DWM3000_SET_DATA[7]=RF_test_En;
		DWM3000_SET_EN=1;
	}
	if(!HasInit && DWM3000_SET_EN)
	{
		HasInit = 1;
		DWM3000_SET_EN = 0;
	}
	
	if(DWM3000_SET_EN && HasInit) 
	{
		dwt_forcetrxoff();
		DWM3000_Init(); //如果被改变，执行初始化
		if(RF_test_En)
			Dw3000_Rf_Handle();
		#if (MODULE_USE != MODULE_PG17)
		OLED_Clear(); 
		OLED_display();
		#endif
	}
}


/******************************************************************************
												         DW3000初始化
*******************************************************************************/
void DWM3000_Init(void)
{
	uint32_t devid;
//	spi_set_rate_low();
	spi_set_rate_high();
	reset_DWIC();
	Delay_ms(10);
	while (!dwt_checkidlerc()) /* Need to make sure DW IC is in IDLE_RC before proceeding */
    { };
	if(dwt_initialise(DWT_DW_INIT) == DWT_ERROR)
	{       
		while (1)
		{ };
	}
	
	#if USE_PA
	dwt_setfinegraintxseq(0); 
	//dwt_repeated_cw(0xff,0xff);
	dwt_setlnapamode(DWT_LNA_ENABLE|DWT_PA_ENABLE);
	#endif
	
	config.chan = AIR_Chan[FLASH_Channel];
	config.dataRate = DataRate[FLASH_Data_rat];
	/* Configure DW IC. See NOTE 5 below. */
	if(dwt_configure(&config) == DWT_ERROR) /* if the dwt_configure returns DWT_ERROR either the PLL or RX calibration has failed the host should reset the device */
	{
		while (1)
		{ };
	}
	
	//对发送和接收延时进行分比例 目前平分
	Ant_tx_delay = (double)FLASH_ANT_DLY * 0.5;
	Ant_rx_delay = (double)FLASH_ANT_DLY * 0.5;
	/* Configure the TX spectrum parameters (power PG delay and PG Count) */
	dwt_configuretxrf(&txconfig_options);
	dwt_setrxantennadelay(Ant_rx_delay);
	dwt_settxantennadelay(Ant_tx_delay);
	dwt_configciadiag(1);
	
	devid = (dwt_readdevid() >> 8) & 0x000000FF;
	Module_chip = devid;
	
	if(FLASH_is_use_uwb_trim)
	{
		spi_set_rate_low();//降低SPI频率
		dwt_setxtaltrim(FLASH_uwb_trim);
		spi_set_rate_high();//回复SPI频率
	}
	
	switch(FLASH_Data_rat)//空中速率不同，那么看门狗报错计算时间也不同 DW3000没有110K
	{
		//为850K空中速率
		case 0: ERROR_MAX=500;
				break;
		//为6M8空中速率
		case 1: ERROR_MAX=300;
				break;
		default:break;
	}
}


/******************************************************************************
							     主函数
*******************************************************************************/
int main(void)
{
	peripherals_init();
	
	LED_OFF();
	DWM3000_Init();
	
	while(1)
	{
		MODBUS_event();
		AT_event();
		
		KEY_SCAN();     //按键扫描 PG1.7无按键
		if(Config_Mode)  //进入配置模式后 不执行下面动作
			continue;
		
		DWM3000_check();//时刻检查配置是否被改变
		
		if(RF_test_En)
			continue;
		
		switch(Flash_Device_Mode)
		{
			case 0:  //标签
			{		
				if(Flash_Ranging_Mode == 0)	
					MODE_TAG_DS();
				if(Flash_Ranging_Mode == 1)
					Mode_Tag_HDS(); 
				break;					
			}	
								
			case 1:  //次基站
			{		
				if(Flash_Ranging_Mode == 0)	
					MODE_SUB_ANCHOR_DS();
				if(Flash_Ranging_Mode == 1)
					Mode_Sub_Anchor_HDS();
				break;
			}						
						
			case 2:  //主基站
			{
				if(Range_cfg.range_id != 0 && Range_cfg.range_en != 0)
				{
					u8 ret = 0;
					
					if(Range_cfg.range_id >> 8 == 0xFF)
					{
						ret = Mode_MainAnchor_RANGE(Range_cfg.range_id >> 8,Range_cfg.range_id & 0x00FF);
						if(ret == 1)
						{
							Modbus_writeRangeData(Range_cfg.range_flag,Range_cfg.range_id,Range_cfg.range_dist);
							Range_cfg.range_id = 0;
							Range_cfg.range_flag = 0;
							Range_cfg.range_dist = 0;
						}
					}
					else if(Range_cfg.range_id >> 8 != 0xFF)
					{
						ret = Mode_SubAnchor_RANGE(Range_cfg.range_id >> 8,Range_cfg.range_id & 0x00FF);
						if(ret == 1)
						{
							Modbus_writeRangeData(Range_cfg.range_flag,Range_cfg.range_id,Range_cfg.range_dist);
							Range_cfg.range_id = 0;
							Range_cfg.range_flag = 0;
							Range_cfg.range_dist = 0;
						}
					}
				}
				else if(Range_cfg.range_en == 0)
				{
					if(Flash_Ranging_Mode == 0)
						MODE_MAJOR_ANCHOR_DS();
					if(Flash_Ranging_Mode == 1)
						Mode_MainAnchor_HDS();
				}
				break;
			}
		}								
	}
		
}


