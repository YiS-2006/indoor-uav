#include "Tick.h"
#include "stm32f10x.h"
#include "UART4.h"

/**
  * MAVLink 最小接收端：只解析三件事
  *   消息 0  HEARTBEAT            —— 判断飞控是否在说话
  *   消息 33 GLOBAL_POSITION_INT  —— 取 relative_alt(毫米)，相对起飞点高度
  *   消息 1  SYS_STATUS           —— 取 voltage_battery(毫伏)
  * 其余消息按长度跳过，不解析
  * 做法：先攒字节进缓冲，再在缓冲里找帧头，校验通过才采纳
  */

unsigned char mav_buf[1024];			//接收缓冲，够放 60 多帧
unsigned int mav_len;				//缓冲内有效字节数
unsigned int mav_frames;			//已采纳的帧数
signed short mav_height;			//相对起飞点高度，厘米
unsigned short mav_volt;			//电池电压，毫伏
unsigned int mav_calls;				//Update 调用次数，一次约 9 毫秒
unsigned int mav_last_hb;			//最近一次心跳时的调用计数
unsigned long mav_bytes;			//累计收到的字节数，用于区分没收到和收到乱码
unsigned int mav_stx;				//帧头字节 0xFD/0xFE 命中次数，和字节数一起判断数据像不像 MAVLink
unsigned char mav_armed;			//飞控心跳里的解锁标志
unsigned long mav_mode;				//飞控心跳里的 custom_mode
float mav_x;						//本地位置，米
float mav_y;
float mav_z;
unsigned char mav_pos_ok;			//收到过 LOCAL_POSITION_NED 就置 1

/**
  * 复位内部状态，上电调用一次
  */
static unsigned long position_time, heartbeat_time, landed_time, range_time;
static unsigned short range_cm;
static unsigned char range_seen;
static unsigned char heartbeat_seen, landed_seen, landed_state;
static unsigned long position_sequence;

void MAVLink_Init(void)
{
	mav_len = 0;
	mav_frames = 0;
	mav_height = 0;
	mav_volt = 0;
	mav_calls = 0;
	mav_last_hb = 0;
	mav_bytes = 0;
	mav_stx = 0;
	mav_armed = 0;
	mav_mode = 0;
	mav_x = 0;
	mav_y = 0;
	mav_z = 0;
	mav_pos_ok = 0;
	heartbeat_seen = landed_seen = range_seen = 0;
	position_sequence = 0;
}

/**
  * CRC16/MCRF4XX 累计一位，初值 0xFFFF，末位再喂 crc_extra
  * 算法本身需要位运算，这里用乘除法等价实现，不写移位
  */
unsigned short MAVLink_CrcByte(unsigned char data, unsigned short crc)
{
	unsigned char tmp;
	unsigned short out;

	tmp = data ^ (unsigned char)(crc % 256);
	tmp = (tmp ^ (unsigned char)((tmp * 16) % 256)) % 256;
	out = (crc / 256) ^ (unsigned short)(tmp * 256) ^ (unsigned short)(tmp * 8) ^ (unsigned short)(tmp / 16);
	return out;
}

/**
  * 取载荷第 offset 字节；offset 超出实际载荷长度时按 0 处理
  * 原因：MAVLink v2 会把载荷末尾的 0 截掉
  */
unsigned char MAVLink_PayloadByte(unsigned int base, unsigned char offset, unsigned char len)
{
	if (offset < len)
	{
		return mav_buf[base + offset];
	}
	return 0;
}

/**
  * 四个字节按小端拼成浮点，用于 LOCAL_POSITION_NED
  */
float MAVLink_ToFloat(unsigned char b0, unsigned char b1, unsigned char b2, unsigned char b3)
{
	union
	{
		unsigned long u;
		float f;
	} cvt;

	cvt.u = 0;
	cvt.u = cvt.u + (unsigned long)b0;
	cvt.u = cvt.u + (unsigned long)b1 * 256;
	cvt.u = cvt.u + (unsigned long)b2 * 65536;
	cvt.u = cvt.u + (unsigned long)b3 * 16777216;
	return cvt.f;
}

/**
  * 缓冲满了丢最旧的 256 字节，保证最新数据能进来
  */
void MAVLink_DropOldest(void)
{
	unsigned int j;

	for (j = 0; j < 512; j++)
	{
		mav_buf[j] = mav_buf[512 + j];
	}
	mav_len = 512;
}

/**
  * 在缓冲里扫描完整帧并解析，处理完把剩余数据前移
  */
void MAVLink_Scan(void)
{
	unsigned int i;
	unsigned int j;
	unsigned int base;
	unsigned int frame_len;
	unsigned char payload_len;
	unsigned char msgid_0;
	unsigned char msgid_1;
	unsigned char msgid_2;
	unsigned char msgid;
	unsigned char extra;
	unsigned short crc;
	unsigned short crc_rx;
	unsigned long value;
	long temp;

	i = 0;
	while (i + 12 <= mav_len)
	{
		payload_len = mav_buf[i + 1];
		frame_len = 0;
		base = 0;
		msgid = 0;
		extra = 255;								//255 表示"不认识这条消息，不校验"

		if (mav_buf[i] == 0xFE)						//MAVLink v1，头 6 字节
		{
			mav_stx = mav_stx + 1;
			frame_len = 8 + payload_len;
			base = i + 6;
			msgid = mav_buf[i + 5];
		}
		else if (mav_buf[i] == 0xFD)				//MAVLink v2，头 10 字节
		{
			mav_stx = mav_stx + 1;
			frame_len = 12 + payload_len;
			base = i + 10;
			msgid_0 = mav_buf[i + 7];
			msgid_1 = mav_buf[i + 8];
			msgid_2 = mav_buf[i + 9];
			if (msgid_1 == 0 && msgid_2 == 0)
			{
				msgid = msgid_0;					//只关心 0~255 的消息号
			}
			else
			{
				msgid = 255;
			}
			if (mav_buf[i + 2] % 2 == 1)			//最低位=1 表示带签名，尾部多 13 字节
			{
				frame_len = frame_len + 13;
			}
		}
		else
		{
			i = i + 1;
			continue;
		}

		if (msgid == 0)
		{
			extra = 50;
		}
		else if (msgid == 1)
		{
			extra = 124;
		}
		else if (msgid == 33)
		{
			extra = 104;
		}
		else if (msgid == 32)
		{
			extra = 185;
		}
		else if (msgid == 132)
		{
			extra = 85;
		}
		else if (msgid == 245)
		{
			extra = 130;
		}

		if (payload_len > 64)					//长度离谱，肯定是假帧头，跳过这个字节
		{
			i = i + 1;
			continue;
		}

		if (frame_len > mav_len - i)			//这一帧还没收全
		{
			break;
		}

		if (extra != 255)							//认识的消息必须过校验
		{
			crc = 65535;
			j = i + 1;
			while (j < base + payload_len)
			{
				crc = MAVLink_CrcByte(mav_buf[j], crc);
				j = j + 1;
			}
			crc = MAVLink_CrcByte(extra, crc);
			crc_rx = mav_buf[base + payload_len] + mav_buf[base + payload_len + 1] * 256;
			if (crc != crc_rx)
			{
				i = i + 1;
				continue;
			}
			mav_frames = mav_frames + 1;			//只统计校验通过的已知消息，乱码不进这个数
		}

		if (msgid == 0 && payload_len >= 7 &&
		    mav_buf[base - (mav_buf[i] == 0xFE ? 3 : 5)] == 1 &&
		    mav_buf[base - (mav_buf[i] == 0xFE ? 2 : 4)] == 1 &&
		    MAVLink_PayloadByte(base, 5, payload_len) == 12)
		{
			heartbeat_time = Tick_Ms();
			heartbeat_seen = 1;
			mav_last_hb = mav_calls;				//记下心跳时刻

			value = MAVLink_PayloadByte(base, 0, payload_len);
			value = value + (unsigned long)MAVLink_PayloadByte(base, 1, payload_len) * 256;
			value = value + (unsigned long)MAVLink_PayloadByte(base, 2, payload_len) * 65536;
			value = value + (unsigned long)MAVLink_PayloadByte(base, 3, payload_len) * 16777216;
			mav_mode = value;

			if (MAVLink_PayloadByte(base, 6, payload_len) >= 128)	//bit7 = 已解锁
			{
				mav_armed = 1;
			}
			else
			{
				mav_armed = 0;
			}
		}
		else if (msgid == 32 && payload_len >= 4 &&
		         mav_buf[base - (mav_buf[i] == 0xFE ? 3 : 5)] == 1 &&
		         mav_buf[base - (mav_buf[i] == 0xFE ? 2 : 4)] == 1)
		{
			mav_x = MAVLink_ToFloat(MAVLink_PayloadByte(base, 4, payload_len),
			                        MAVLink_PayloadByte(base, 5, payload_len),
			                        MAVLink_PayloadByte(base, 6, payload_len),
			                        MAVLink_PayloadByte(base, 7, payload_len));
			mav_y = MAVLink_ToFloat(MAVLink_PayloadByte(base, 8, payload_len),
			                        MAVLink_PayloadByte(base, 9, payload_len),
			                        MAVLink_PayloadByte(base, 10, payload_len),
			                        MAVLink_PayloadByte(base, 11, payload_len));
			mav_z = MAVLink_ToFloat(MAVLink_PayloadByte(base, 12, payload_len),
			                        MAVLink_PayloadByte(base, 13, payload_len),
			                        MAVLink_PayloadByte(base, 14, payload_len),
			                        MAVLink_PayloadByte(base, 15, payload_len));
			mav_pos_ok = 1;
			position_time = Tick_Ms();
			++position_sequence;
		}
		else if (msgid == 132 && payload_len >= 13 &&
		         mav_buf[base - (mav_buf[i] == 0xFE ? 3 : 5)] == 1 &&
		         MAVLink_PayloadByte(base, 12, payload_len) == 25)
		{
			unsigned short min_cm, max_cm;
			min_cm = mav_buf[base + 4] + 256U * mav_buf[base + 5];
			max_cm = mav_buf[base + 6] + 256U * mav_buf[base + 7];
			range_cm = mav_buf[base + 8] + 256U * mav_buf[base + 9];
			range_seen = range_cm != 0 && range_cm >= min_cm && range_cm <= max_cm;
			range_time = Tick_Ms();
		}
		else if (msgid == 245 && mav_buf[base - (mav_buf[i] == 0xFE ? 3 : 5)] == 1 &&
		         mav_buf[base - (mav_buf[i] == 0xFE ? 2 : 4)] == 1)
		{
			landed_state = MAVLink_PayloadByte(base, 1, payload_len);
			landed_time = Tick_Ms();
			landed_seen = 1;
		}
		else if (msgid == 33)
		{
			value = MAVLink_PayloadByte(base, 16, payload_len);
			value = value + (unsigned long)MAVLink_PayloadByte(base, 17, payload_len) * 256;
			value = value + (unsigned long)MAVLink_PayloadByte(base, 18, payload_len) * 65536;
			value = value + (unsigned long)MAVLink_PayloadByte(base, 19, payload_len) * 16777216;
			temp = (long)value;						//同一组比特按有符号解释
			mav_height = (signed short)(temp / 10);	//毫米转厘米
		}
		else if (msgid == 1)
		{
			value = MAVLink_PayloadByte(base, 14, payload_len);
			value = value + (unsigned long)MAVLink_PayloadByte(base, 15, payload_len) * 256;
			if (value > 30000)						//超过 30V 视为无效数据
			{
				value = 0;
			}
			mav_volt = (unsigned short)value;
		}

		i = i + frame_len;
	}

	if (i > 0)										//把没处理完的尾部数据挪到开头
	{
		for (j = 0; j < mav_len - i; j++)
		{
			mav_buf[j] = mav_buf[i + j];
		}
		mav_len = mav_len - i;
	}
}

/**
  * 主循环里周期调用：先把串口里的字节搬进缓冲，再扫一遍
  */
void MAVLink_Update(void)
{
	unsigned char data;
	unsigned int k;

	mav_calls = mav_calls + 1;

	k = 0;
	while (UART4_DataReady() == 1 && k < 512)
	{
		data = UART4_GetByte();
		mav_bytes = mav_bytes + 1;
		if (mav_len < 1024)
		{
			mav_buf[mav_len] = data;
			mav_len = mav_len + 1;
		}
		else
		{
			MAVLink_DropOldest();
			mav_buf[mav_len] = data;
			mav_len = mav_len + 1;
		}
		k = k + 1;
	}

	MAVLink_Scan();
}

/**
  * 取高度，单位厘米，相对起飞点
  */
signed short MAVLink_GetHeightCm(void)
{
	return mav_height;
}

/**
  * 取电池电压，单位毫伏
  */
unsigned short MAVLink_GetVoltMv(void)
{
	return mav_volt;
}

/**
  * 近 3 秒内收到过心跳就算链路正常
  */
unsigned char MAVLink_IsAlive(void)
{
	if (mav_last_hb == 0)
	{
		return 0;
	}
	if (mav_calls - mav_last_hb < 300)
	{
		return 1;
	}
	return 0;
}

/**
  * 已采纳的帧数，用来判断解析器是否在工作
  */
unsigned int MAVLink_GetFrameCount(void)
{
	return mav_frames;
}

/**
  * 累计收到的字节数，0 表示串口一个字节都没进来
  */
unsigned long MAVLink_GetByteCount(void)
{
	return mav_bytes;
}

/**
  * 清空接收缓冲，切换波特率时调用，避免新旧数据混在一起
  */
void MAVLink_Flush(void)
{
	mav_len = 0;
}

/**
  * 帧头命中次数，配合字节数判断数据流是不是 MAVLink
  */
unsigned int MAVLink_GetStxCount(void)
{
	return mav_stx;
}

/**
  * 飞控是否已解锁
  */
unsigned char MAVLink_IsArmed(void)
{
	return mav_armed;
}

/**
  * 飞控当前 custom_mode
  */
unsigned long MAVLink_GetMode(void)
{
	return mav_mode;
}

/**
  * 是否已收到过本地位置
  */
unsigned char MAVLink_HavePos(void)
{
	return mav_pos_ok;
}

float MAVLink_GetX(void)
{
	return mav_x;
}

float MAVLink_GetY(void)
{
	return mav_y;
}

float MAVLink_GetZ(void)
{
	return mav_z;
}

unsigned char MAVLink_HeartbeatFresh(unsigned long now)
{
    return heartbeat_seen && now - heartbeat_time <= 1800UL;
}

unsigned char MAVLink_PositionFresh(unsigned long now)
{
    return mav_pos_ok && now - position_time <= 400UL;
}

unsigned char MAVLink_OnGround(unsigned long now)
{
    return landed_seen && now - landed_time <= 1800UL && landed_state == 1;
}

unsigned long MAVLink_PositionSequence(void)
{
    return position_sequence;
}

unsigned char MAVLink_RangeValid(unsigned long now)
{
    return range_seen && now - range_time <= 1500UL;
}

unsigned short MAVLink_RangeCm(void)
{
    return range_cm;
}
