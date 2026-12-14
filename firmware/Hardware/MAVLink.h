#ifndef __MAVLINK_H
#define __MAVLINK_H

void MAVLink_Init(void);
void MAVLink_Update(void);
void MAVLink_Flush(void);
signed short MAVLink_GetHeightCm(void);
unsigned short MAVLink_GetVoltMv(void);
unsigned char MAVLink_IsAlive(void);
unsigned int MAVLink_GetFrameCount(void);
unsigned long MAVLink_GetByteCount(void);
unsigned int MAVLink_GetStxCount(void);
unsigned short MAVLink_CrcByte(unsigned char data, unsigned short crc);
unsigned char MAVLink_IsArmed(void);
unsigned long MAVLink_GetMode(void);
unsigned char MAVLink_HavePos(void);
float MAVLink_GetX(void);
float MAVLink_GetY(void);
float MAVLink_GetZ(void);

unsigned char MAVLink_HeartbeatFresh(unsigned long now);
unsigned char MAVLink_PositionFresh(unsigned long now);
unsigned char MAVLink_OnGround(unsigned long now);
unsigned long MAVLink_PositionSequence(void);

unsigned char MAVLink_RangeValid(unsigned long now);
unsigned short MAVLink_RangeCm(void);

#endif
