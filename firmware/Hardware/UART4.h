#ifndef __UART4_H
#define __UART4_H

void UART4_Init(void);
void UART4_ClearBuf(void);
void UART4_SetBaud(unsigned int baud);
unsigned char UART4_DataReady(void);
unsigned char UART4_GetByte(void);
void UART4_SendByte(unsigned char data);
unsigned int UART4_GetErrCount(void);

#endif
