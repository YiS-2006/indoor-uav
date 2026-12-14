#ifndef __PWM_H
#define __PWM_H

void PWM_Init(void);
void PWM_SetPulse(unsigned short us);
void PWM_Release(void);
void PWM_Hold(void);

#endif
