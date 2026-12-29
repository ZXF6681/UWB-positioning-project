#ifndef _SQUEUE_H
#define _SQUEUE_H

#include "stdint.h"
#include "stdio.h"
#include "stdlib.h"

#define SQUEUE_MAX_LEN 5
#define SQUEUE_DATA_MAX_LEN 64

typedef struct
{
	uint8_t data_len;
	uint8_t data_buff[SQUEUE_DATA_MAX_LEN];
}__attribute((packed)) SQueue_data_t;


typedef struct 
{
	SQueue_data_t data[SQUEUE_MAX_LEN];  /* 数据 */
	int front;  /* 队列头 */
	int rear;   /* 队列尾 */
}__attribute((packed)) SQueue_t;


SQueue_t* SQueue_create(void);
uint8_t SQueue_is_full(SQueue_t* Q_ptr);
uint8_t SQueue_is_empty(SQueue_t* Q_ptr);
uint8_t SQueue_enqueue(SQueue_t* Q_ptr, uint8_t* data, uint8_t len);
uint8_t SQueue_outqueue(SQueue_t* Q_ptr, SQueue_data_t *data);


#endif
