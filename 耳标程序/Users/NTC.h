#ifndef __NTC_H
#define __NTC_H

#include <stdint.h>

#define NTC_ADC_RESOLUTION  10

#define NTC_R25             10000
#define NTC_B_VALUE         3950
#define NTC_R_BALANCE       10000

typedef struct
{
    float temperature;
    uint16_t adc_value;
    float resistance;
} NTC_Data_t;

void NTC_Init(void);
uint8_t NTC_Read(NTC_Data_t *data);

#endif
