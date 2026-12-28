#ifndef __MAX30102_H
#define __MAX30102_H

#include <stdint.h>
#include <stdbool.h>

#define MAX30102_I2C_ADDR    0x57

#define REG_INT_STATUS1      0x00
#define REG_INT_STATUS2      0x01
#define REG_INTR_ENABLE_1    0x02
#define REG_INTR_ENABLE_2    0x03
#define REG_FIFO_WR_PTR      0x04
#define REG_FIFO_OVF_CTR     0x05
#define REG_FIFO_RD_PTR      0x06
#define REG_FIFO_DATA        0x07
#define REG_FIFO_CONFIG      0x08
#define REG_MODE_CONFIG      0x09
#define REG_SPO2_CONFIG      0x0A
#define REG_LED1_PA          0x0C
#define REG_LED2_PA          0x0D
#define REG_PILOT_PA         0x10
#define REG_MULTI_LED_CTRL1  0x11
#define REG_MULTI_LED_CTRL2  0x12
#define REG_TEMP_INT         0x1F
#define REG_TEMP_FRAC        0x20
#define REG_TEMP_CONFIG      0x21
#define REG_PROX_INT_THRESH  0x30
#define REG_REV_ID           0xFE
#define REG_PART_ID          0xFF

bool MAX30102_Init(void);
bool MAX30102_Check(void);
void MAX30102_Reset(void);
uint8_t MAX30102_ReadReg(uint8_t reg);

void MAX30102_StartSensor(void);
void MAX30102_StopSensor(void);
bool MAX30102_IsFIFOReady(uint8_t *available);
bool MAX30102_ReadFIFO(uint32_t *ir_val, uint32_t *red_val);
void MAX30102_ClearFIFO(void);

#endif
