#include "NTC.h"
#include "nrf_adc.h"
#include "nrf_gpio.h"
#include "nrf_delay.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define KELVIN_OFFSET 273.15


static uint16_t NTC_ReadADC(void)
{
    uint16_t result;
    
    // 启用ADC
    NRF_ADC->ENABLE = ADC_ENABLE_ENABLE_Enabled;
    
    NRF_ADC->CONFIG = (ADC_CONFIG_RES_10bit << ADC_CONFIG_RES_Pos) |
                      (ADC_CONFIG_INPSEL_AnalogInputOneThirdPrescaling << ADC_CONFIG_INPSEL_Pos) |
                      (ADC_CONFIG_REFSEL_VBG << ADC_CONFIG_REFSEL_Pos) |
                      (ADC_CONFIG_PSEL_AnalogInput4 << ADC_CONFIG_PSEL_Pos);
    
    NRF_ADC->TASKS_START = 1;
    
    while(NRF_ADC->BUSY)
    {
    }
    
    result = NRF_ADC->RESULT;
    
    NRF_ADC->TASKS_STOP = 1;
    
    // 禁用ADC
    NRF_ADC->ENABLE = ADC_ENABLE_ENABLE_Disabled;
    
    return result;
}

static float NTC_CalculateResistance(uint16_t adc_value)
{
    float voltage_ratio;
    float resistance;
    
    if (adc_value == 0)
    {
        return 1000000.0f;
    }
    
    voltage_ratio = (float)adc_value / 1023.0f;
    
    resistance = (NTC_R_BALANCE * voltage_ratio) / (1.0f - voltage_ratio);
    
    return resistance;
}

static float NTC_CalculateTemperature(float resistance)
{
    float temp_kelvin;
    float temp_celsius;
    
    temp_kelvin = 1.0f / (1.0f / (KELVIN_OFFSET + 25.0f) + logf(resistance / NTC_R25) / NTC_B_VALUE);
    
    temp_celsius = temp_kelvin - KELVIN_OFFSET;
    
    return temp_celsius;
}

uint8_t NTC_Read(NTC_Data_t *data)
{
    uint16_t adc_sum = 0;
    uint8_t i;
    
    for (i = 0; i < 5; i++)
    {
        adc_sum += NTC_ReadADC();
        nrf_delay_ms(2);
    }
    
    data->adc_value = adc_sum / 5;
    
    data->resistance = NTC_CalculateResistance(data->adc_value);
    
    data->temperature = NTC_CalculateTemperature(data->resistance);
    
    return 1;
}
