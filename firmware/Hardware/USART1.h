#ifndef __USART1_H
#define __USART1_H

void USART1_Init(void);
void USART1_SetBaud(unsigned int baud);
unsigned char USART1_DataReady(void);
unsigned char USART1_GetByte(void);
void USART1_SendByte(unsigned char data);

#endif
