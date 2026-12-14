#include "stm32f10x.h"
#include "UART5.h"

/**
  * 按协议打包一帧并发送，共16字节
  * 帧格式：AA 55 | 长度0C | 载荷12字节 | 校验和
  * 校验：字节2~14累加取低8位
  * 多字节字段一律大端（高字节在前），PC端按同样顺序解析
  */
void HC12_SendFrame(signed short height_cm, unsigned short volt_mv,
                    unsigned char mode, unsigned char target,
                    unsigned char phase, unsigned char events,
                    unsigned char link, unsigned char seq)
{
	unsigned char buf[16];
	unsigned char sum;
	unsigned char i;

	buf[0] = 0xAA;										//帧头1
	buf[1] = 0x55;										//帧头2
	buf[2] = 12;										//载荷长度

	buf[3] = (unsigned char)((height_cm >> 8) & 0xFF);	//高度高字节
	buf[4] = (unsigned char)(height_cm & 0xFF);			//高度低字节
	buf[5] = (unsigned char)((volt_mv >> 8) & 0xFF);	//电压高字节
	buf[6] = (unsigned char)(volt_mv & 0xFF);			//电压低字节
	buf[7] = mode;										//执行方式
	buf[8] = target;									//当前目标
	buf[9] = phase;										//任务阶段
	buf[10] = events;									//事件位
	buf[11] = link;										//链路状态
	buf[12] = seq;										//包序号
	buf[13] = 0;										//预留
	buf[14] = 0;										//预留

	sum = 0;
	for (i = 2; i <= 14; i++)
	{
		sum = sum + buf[i];
	}
	buf[15] = sum;										//校验和

	for (i = 0; i < 16; i++)
	{
		UART5_SendByte(buf[i]);
	}
}
