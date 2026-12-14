#ifndef __NRF24_H
#define __NRF24_H

void NRF24_Init(void);
void NRF24_RxMode(void);
unsigned char NRF24_DataReady(void);
unsigned char NRF24_ReadPayload(void);
unsigned char NRF24_ReadReg(unsigned char reg);
void NRF24_WriteReg(unsigned char reg, unsigned char value);
void NRF24_ClearFlags(void);

#endif
