#ifndef __modbus_H
#define __modbus_H

#include "port.h"
#include "Twr.h"



void MODBUS_event(void);
void MODBUS_datain(void); 
void MODBUS_dataout(void); 
void Modbus_writeRecvData(uint8_t id, uint8_t* temp, uint8_t data_len);
void MODBUS_writeRtlsData(uint16_t ID,Cal_data_t *cal_data,dwt_rxdiag_t *_rx_diag,uint32_t * ts);
void Modbus_writeTagoutput_Data(uint32_t success_flag, uint16_t *Dist, int16_t *Rtls);
void Modbus_writeRangeData(uint16_t flag, uint16_t ID,uint16_t Dist);
void Modbus_writeRemoteCfgData(uint8_t *data, uint8_t data_len);

unsigned int CRC_Calculate(unsigned char *pdata,uint16_t num);
extern unsigned short modbus_reg[];




#endif	



