#include "SQueue.h"
#include "string.h"

//级联数据队列实现 主要是发送

SQueue_t* SQueue_create(void)
{
	SQueue_t* Q_ptr = (SQueue_t*)malloc(sizeof(SQueue_t));
	if(Q_ptr == NULL)
	{
		return NULL;
	}
	memset(Q_ptr->data,0,sizeof(Q_ptr->data));
	Q_ptr->front = 0;
	Q_ptr->rear = 0;
	return Q_ptr;
}

uint8_t SQueue_is_empty(SQueue_t* Q_ptr)
{
	return (Q_ptr->front == Q_ptr->rear ? 1 : 0);
}

uint8_t SQueue_is_full(SQueue_t* Q_ptr)
{
	return ((Q_ptr->rear + 1) % SQUEUE_MAX_LEN == Q_ptr->front ? 1 : 0);
}

uint8_t SQueue_enqueue(SQueue_t* Q_ptr, uint8_t* data, uint8_t len)
{
	if(SQueue_is_full(Q_ptr))  //队列已满 无法添加
	{
		return 0;
	}
	memcpy(Q_ptr->data[Q_ptr->rear].data_buff ,data, len);
	Q_ptr->data[Q_ptr->rear].data_len = len;
	Q_ptr->rear = (Q_ptr->rear + 1) % SQUEUE_MAX_LEN;
	return 1;
}

uint8_t SQueue_outqueue(SQueue_t* Q_ptr, SQueue_data_t *data)
{
	if(SQueue_is_empty(Q_ptr))  //队列为空 无法出队
	{
		return 0;
	}
	data->data_len = Q_ptr->data[Q_ptr->front].data_len;
	memcpy(data->data_buff,Q_ptr->data[Q_ptr->front].data_buff,Q_ptr->data[Q_ptr->front].data_len);
	Q_ptr->front = (Q_ptr->front + 1) % SQUEUE_MAX_LEN;
	return 1;
}




