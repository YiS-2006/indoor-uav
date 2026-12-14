#ifndef __MAVLINKTX_H
#define __MAVLINKTX_H

void MAVLinkTx_Init(void);
void MAVLinkTx_Heartbeat(void);
void MAVLinkTx_SetMode(unsigned long custom_mode);
void MAVLinkTx_SetOrigin(long lat, long lon, long alt);
void MAVLinkTx_CommandLong(unsigned int command, float p1, float p2);
void MAVLinkTx_SetPosition(float x, float y, float z);

#endif
