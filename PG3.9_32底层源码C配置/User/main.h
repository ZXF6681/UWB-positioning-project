#ifndef __MAIN_H
#define __MAIN_H

#include "stm32f10x.h"
#include "deca_device_api.h"
#include "deca_regs.h"
#include "deca_spi.h"

#define MODULE_PG17   0
#define MODULE_PG25   1
#define MODULE_PG36   2
#define MODULE_PGPLUS 3
#define MODULE_PGRB   4
#define MODULE_PG23   5
#define MODULE_PG39   6

#define MODULE_USE 	MODULE_PG39 //修改这里对应使用不同的模块 本代码可适用于PG2.3 和 PG3.9

#if (MODULE_USE == MODULE_PG36 || MODULE_USE == MODULE_PG39) 
#define USE_PA        1          //PA模块使能 1使用PA 需硬件为PA模块 0不使用PA
#else
#define USE_PA        0
#endif


#define USB_LIBRARY_NOTUSE 0   
#define USB_LIBRARY_STM32  1
#define USB_LIBRARY_GD32   2

#define USART3_USE_USB 	1	//是否使用模拟usb 如果使用 则代码后续usart3的实现实际是st/gd的模拟usb

#if USART3_USE_USB 
#define USB_LIBRARY_USE   USB_LIBRARY_STM32  //这里根据实际情况修改不同主控对应的模拟USB库
#else
#define USB_LIBRARY_USE   USB_LIBRARY_NOTUSE
#endif


#define firmware_version 68 //固件版本号 
#define firmware_structure 1 //模块配置信息：0：b配置 1：c配置

#define TAG_SAVE_MAX_NUM  100  //最大flash中保存的标签数量 不建议修改 如修改 需要注意stmflash和modbus里面对应部分实现

/*
*  实际使用最大的标签数量 对应标签ID设置范围也会受影响，比如设置成50，则标签ID范围为0-49
*  该值会影响单片机ram资源 后续可根据具体项目需求更改即可
*  对于B配置模块，由于不需要计算坐标，设置100即可。而C配置建议满足下面规则:
*  在非U/UX模块下，USART3_USE_USB为0，可以设置100。
*  但USART3_USE_USB为1的情况下，建议设置为50
*/
#define TAG_USE_MAX_NUM   50   

#if TAG_USE_MAX_NUM > TAG_SAVE_MAX_NUM
#error "{TAG_USE_MAX_NUM} need to be less than {TAG_SAVE_MAX_NUM}"
#endif


/* Default communication configuration. We use default non-STS DW mode. */
static dwt_config_t config = {
    5,               /* Channel number. */
    DWT_PLEN_128,    /* Preamble length. Used in TX only. */
    DWT_PAC8,        /* Preamble acquisition chunk size. Used in RX only. */
    9,               /* TX preamble code. Used in TX only. */
    9,               /* RX preamble code. Used in RX only. */
    1,               /* 0 to use standard 8 symbol SFD, 1 to use non-standard 8 symbol, 2 for non-standard 16 symbol SFD and 3 for 4z 8 symbol SDF type */
    DWT_BR_6M8,      /* Data rate. */
    DWT_PHRMODE_STD, /* PHY header mode. */
    DWT_PHRRATE_STD, /* PHY header rate. */
    (129 + 8 - 8),   /* SFD timeout (preamble length + 1 + SFD length - PAC size). Used in RX only. */
    DWT_STS_MODE_OFF,
    DWT_STS_LEN_64,  /* STS length, see allowed values in Enum dwt_sts_lengths_e */
    DWT_PDOA_M0      /* PDOA mode off */
};

/*
 * TX Power Configuration Settings
 */
/* Values for the PG_DELAY and TX_POWER registers reflect the bandwidth and power of the spectrum at the current
 * temperature. These values can be calibrated prior to taking reference measurements. */
static dwt_txconfig_t txconfig_options =
{
    0x34,           /* PG delay. */
    0xfdfdfdfd,      /* TX power. */
    0x0             /*PG count*/
};

#define ANCHOR_LIST_COUNT 16
#define SUB_ANC_STARTID   (255 - ANCHOR_LIST_COUNT + 1)

#define ANC_OUTPUT_RTLS   (1 << 0)
#define ANC_OUTPUT_DIST   (1 << 1)
#define ANC_OUTPUT_RXDIAG (1 << 2)
#define ANC_OUTPUT_TS     (1 << 3)

#define TAG_OUTPUT_DIST (1 << 0)
#define TAG_OUTPUT_RTLS (1 << 1)

typedef struct 
{
	int16_t  x;    //x坐标
	int16_t  y;    //y坐标
	int16_t  z;    //z坐标
	uint8_t  en;   //使能：1使用该基站 0：不使用 主基站默认使用
	uint32_t dist; //测得距离	
}Anchor_t;

typedef struct
{
	uint8_t output_en;            //输出使能
	uint8_t output_format;        //输出内容格式选择
	uint8_t ouput_protocal;       //输出协议格式选择
}Tag_output_config_t;

extern Anchor_t Anchor_List[ANCHOR_LIST_COUNT];

extern uint32_t MODBUS_BaudRate[10];

#define UWB_COMMU_DATA_MAXLEN (80)      //数据透传最大长度

typedef struct
{
	uint8_t Data_commu_En;                       //发送方：使能数据发送
	uint8_t Data_commu_RevID;                    //发送方：指定接收者id
	uint8_t Data_commu_len;                      //发送方：发送数据长度
	uint8_t DataBuff[UWB_COMMU_DATA_MAXLEN];     //发送方：发送数据
}__attribute((packed)) Uwb_commu_data_send_t;

typedef struct
{
	uint8_t Data_Has_recv;                        //接收方：是否接收到数据
	uint8_t Data_commu_SenderID;                  //接收方：发送者ID
	uint8_t Data_commu_len;                       //接收方：接收到的数据长度
	uint8_t DataBuff[UWB_COMMU_DATA_MAXLEN];      //接收方：接收到的数据
}__attribute((packed)) Uwb_commu_data_recv_t;

typedef struct 
{
	Uwb_commu_data_send_t Sender;                 //发送方结构
	Uwb_commu_data_recv_t Recver;                 //接收方结构
}__attribute((packed)) Uwb_commu_data_t;

extern Uwb_commu_data_t* const Uwb_commu_helper_ptr;

typedef struct
{
	uint8_t range_en;         //基站相互测距使能标志
	uint8_t range_max_num;    //基站相互测距一次动作测距总数
	uint16_t range_id;        //高八位：本次测距发起者ID 低八位：本次测距被动者ID
	uint16_t range_flag;      //本次测距动作成功标志位
	uint16_t range_dist;      //本次测距动作测距结果
}__attribute((packed)) Anc_range_cfg_t;

extern Anc_range_cfg_t * const Range_cfg_ptr;

extern uint16_t ERROR_FLAG;  //测距错误计算次数标志位，达到一定次数跳出
extern uint16_t ERROR_MAX;

extern  uint16_t   Flash_Usart_BaudRate;   //设备串口通讯波特率 0：4800  1：9600 2：14400 3：19200 4：38400 5：56000 6：57600 7：115200  8：128000 9：256000
extern  uint16_t   Flash_Modbus_ADDR;        //Modbus ID号 
extern  uint16_t   Flash_structure_Mode;     //0:测距模式 1：二维定位模式 2：三维定位模式
extern  uint16_t   Flash_Ranging_Mode;        //测距模式
extern  uint16_t   Flash_Device_Mode;       //设备模式 0：标签 1：次基站 2：主基站
extern  uint16_t   Flash_Device_ID;         //高8位为次基站ID，范围0~6  低8位为标签ID 0~99    （程序内部 标签ID为0~247  次基站ID为248~254  主基站ID为255）
extern  uint16_t 	Flash_TAG_NUM;					//测量标签ID
extern  uint8_t 	  Flash_TAG_BUF[100];      //标签ID列表

extern  uint16_t   Flash_FLAG;	 //标志位
extern  uint16_t   FLASH_Channel;              //空中信道
extern  uint16_t   FLASH_Data_rat;             //空中传输速率     
extern  uint16_t   FLASH_ANT_DLY;           //接收延时
extern  uint16_t   FLASH_KALMAN_Q;       	    //卡尔曼滤波-Q
extern  uint16_t   FLASH_KALMAN_R;					    //卡尔曼滤波-R
extern  uint8_t    FLASH_CAL_xyz_En;           //定位解算使能   
extern  uint8_t    FLASH_uwb_trim;             //uwb频偏参数 0-0x3F
extern  uint8_t    FLASH_is_use_uwb_trim;      //是否使用uwb频偏参数

extern  uint16_t   Calculate_Anc;
extern  uint8_t    Print_Mode;
extern  uint8_t    Print_En;

extern  uint16_t   Calculate_EN;       //测量使能
extern uint16_t Last_Caluculate_EN;  
extern  uint32_t		Calculate_FLAG;			//测量状态标志
extern  uint16_t		Calculate_TAG_ID;						//测量执行的标签ID
extern  uint16_t		Calculate_TAG_X;		//测量标签的X轴
extern  uint16_t		Calculate_TAG_Y;		//测量标签的Y轴
extern  uint16_t		Calculate_TAG_Z;     //测量标签的Z轴
extern  uint16_t		Calculate_Station_TAG[8]; //测量标签的距离

extern uint16_t Ant_tx_delay;      //发送天线延时
extern uint16_t Ant_rx_delay;      //接收天线延时

extern uint8_t time_flag;    //计时器定时 大约1ms一次
extern uint16_t time_key_flag; 
extern uint8_t range_time;

extern uint16_t LED_FLAG;
extern uint8_t Module_chip;

extern Tag_output_config_t Tag_outputConfig;
extern uint8_t Anchor_OutputProtocal;         //基站串口输出协议

extern uint8_t RF_test_En;				//硬件测试使能
extern uint8_t RF_test_mode;			//测试频谱的模式

#endif



