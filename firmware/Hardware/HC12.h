#ifndef __HC12_H
#define __HC12_H

void HC12_SendFrame(signed short height_cm, unsigned short volt_mv,
                    unsigned char mode, unsigned char target,
                    unsigned char phase, unsigned char events,
                    unsigned char link, unsigned char seq);

#endif
