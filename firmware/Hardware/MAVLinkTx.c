#include "stm32f10x.h"
#include "UART4.h"
#include "MAVLink.h"

/**
  * MAVLink v2 发送端：只发飞控需要的 5 条消息
  *   0  HEARTBEAT
  *   11 SET_MODE
  *   48 SET_GPS_GLOBAL_ORIGIN
  *   76 COMMAND_LONG
  *   84 SET_POSITION_TARGET_LOCAL_NED
  *
  * 字段顺序与 crc_extra 已用 pymavlink 回环解析校验过，
  * 注意两点容易错的地方：
  *   1. v2 的字段是按类型大小降序排列，不是按 XML 顺序
  *   2. crc_extra 每个消息不同，错一个值飞控就静默丢弃
  */

unsigned char tx_payload[53];		//载荷缓冲，最大是 setpoint 的 53 字节
unsigned char tx_seq;				//帧序号，0~255 循环

/**
  * 复位帧序号，上电调用一次
  */
void MAVLinkTx_Init(void)
{
	tx_seq = 0;
}

/**
  * 小端写入 4 字节无符号数
  */
void Tx_PutLong(unsigned char offset, unsigned long value)
{
	tx_payload[offset] = (unsigned char)(value % 256);
	tx_payload[offset + 1] = (unsigned char)((value / 256) % 256);
	tx_payload[offset + 2] = (unsigned char)((value / 65536) % 256);
	tx_payload[offset + 3] = (unsigned char)((value / 16777216) % 256);
}

/**
  * 小端写入 4 字节有符号数
  */
void Tx_PutSigned(unsigned char offset, long value)
{
	unsigned long bits;

	bits = (unsigned long)value;			//同一组比特按无符号搬运
	Tx_PutLong(offset, bits);
}

/**
  * 小端写入 4 字节无符号短整型
  */
void Tx_PutShort(unsigned char offset, unsigned int value)
{
	tx_payload[offset] = (unsigned char)(value % 256);
	tx_payload[offset + 1] = (unsigned char)((value / 256) % 256);
}

/**
  * 小端写入 4 字节浮点
  */
void Tx_PutFloat(unsigned char offset, float value)
{
	union
	{
		float f;
		unsigned long u;
	} cvt;

	cvt.f = value;
	Tx_PutLong(offset, cvt.u);
}

/**
  * 发送一帧：帧头 10 字节 + 载荷 + CRC 2 字节
  * CRC 覆盖范围是从长度字节到载荷末尾，再喂 crc_extra
  */
void Tx_Send(unsigned char msgid, unsigned char len, unsigned char extra)
{
	unsigned char head[10];
	unsigned int i;
	unsigned short crc;

	head[0] = 0xFD;					//MAVLink v2 帧头
	head[1] = len;
	head[2] = 0;					//不签名
	head[3] = 0;
	head[4] = tx_seq;
	head[5] = 255;					//本机系统号
	head[6] = 1;					//本机组件号
	head[7] = msgid % 256;
	head[8] = (msgid / 256) % 256;
	head[9] = 0;

	for (i = 0; i < 10; i++)
	{
		UART4_SendByte(head[i]);
	}
	for (i = 0; i < len; i++)
	{
		UART4_SendByte(tx_payload[i]);
	}

	crc = 65535;
	for (i = 1; i < 10; i++)			//从长度字节开始，跳过帧头 0xFD
	{
		crc = MAVLink_CrcByte(head[i], crc);
	}
	for (i = 0; i < len; i++)
	{
		crc = MAVLink_CrcByte(tx_payload[i], crc);
	}
	crc = MAVLink_CrcByte(extra, crc);

	UART4_SendByte(crc % 256);
	UART4_SendByte((crc / 256) % 256);

	tx_seq = tx_seq + 1;
}

/**
  * 心跳，让飞控知道外部控制端在线
  */
void MAVLinkTx_Heartbeat(void)
{
	Tx_PutLong(0, 0);				//custom_mode
	tx_payload[4] = 6;				//MAV_TYPE_GCS
	tx_payload[5] = 8;				//MAV_AUTOPILOT_INVALID
	tx_payload[6] = 0;				//base_mode
	tx_payload[7] = 4;				//system_status
	tx_payload[8] = 3;				//mavlink_version
	Tx_Send(0, 9, 50);
}

/**
  * 切换飞行模式，custom_mode 用 PX4 的编码
  *   位置模式 196608、Offboard 393216
  */
void MAVLinkTx_SetMode(unsigned long custom_mode)
{
	Tx_PutLong(0, custom_mode);
	tx_payload[4] = 1;				//target_system
	tx_payload[5] = 1;				//base_mode，1 表示用 custom_mode
	Tx_Send(11, 6, 89);
}

/**
  * 注入全局原点，每次上电只需一次，重复注入会重置 EKF 高度基准
  */
void MAVLinkTx_SetOrigin(long lat, long lon, long alt)
{
	Tx_PutSigned(0, lat);
	Tx_PutSigned(4, lon);
	Tx_PutSigned(8, alt);
	tx_payload[12] = 1;				//target_system
	Tx_Send(48, 13, 41);
}

/**
  * 通用命令，解锁用 400 号、param1=1 解锁、param1=0 上锁
  */
void MAVLinkTx_CommandLong(unsigned int command, float p1, float p2)
{
	unsigned char i;

	for (i = 0; i < 33; i++)
	{
		tx_payload[i] = 0;
	}
	Tx_PutFloat(0, p1);				//param1
	Tx_PutFloat(4, p2);				//param2
	Tx_PutShort(28, command);
	tx_payload[30] = 1;				//target_system
	tx_payload[31] = 1;				//target_component
	tx_payload[32] = 0;				//confirmation
	Tx_Send(76, 33, 152);
}

/**
  * 位置设定点，只给位置，速度和加速度全部忽略
  */
void MAVLinkTx_SetPosition(float x, float y, float z)
{
	unsigned char i;

	Tx_PutLong(0, 0);				//time_boot_ms，填 0 不影响
	Tx_PutFloat(4, x);
	Tx_PutFloat(8, y);
	Tx_PutFloat(12, z);
	for (i = 16; i < 48; i++)		//vx/vy/vz/afx/afy/afz/yaw/yaw_rate 全 0
	{
		tx_payload[i] = 0;
	}
	Tx_PutShort(48, 0x0FF8);		//只用位置
	tx_payload[50] = 1;				//target_system
	tx_payload[51] = 1;				//target_component
	tx_payload[52] = 1;				//MAV_FRAME_LOCAL_NED
	Tx_Send(84, 53, 143);
}
