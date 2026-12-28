#include "MAX30102.h"
#include "twi_master.h"
#include "nrf_delay.h"

#define MAX30102_WRITE_ADDR  (MAX30102_I2C_ADDR << 1)
#define MAX30102_READ_ADDR   (MAX30102_I2C_ADDR << 1 | TWI_READ_BIT)

static bool max30102_register_write(uint8_t reg, uint8_t value)
{
    uint8_t data[2];
    data[0] = reg;
    data[1] = value;
    return twi_master_transfer(MAX30102_WRITE_ADDR, data, 2, TWI_ISSUE_STOP);
}

static bool max30102_register_read(uint8_t reg, uint8_t *value)
{
    bool success;
    success = twi_master_transfer(MAX30102_WRITE_ADDR, &reg, 1, TWI_DONT_ISSUE_STOP);
    if (success)
    {
        success = twi_master_transfer(MAX30102_READ_ADDR, value, 1, TWI_ISSUE_STOP);
    }
    return success;
}

void MAX30102_Reset(void)
{
    max30102_register_write(REG_MODE_CONFIG, 0x40);
    nrf_delay_ms(100);
}

bool MAX30102_Check(void)
{
    uint8_t part_id = 0;
    if (max30102_register_read(REG_PART_ID, &part_id))
    {
        return (part_id == 0x15);
    }
    return false;
}

bool MAX30102_Init(void)
{
    uint8_t val;
    
    max30102_register_write(REG_MODE_CONFIG, 0x40);
    nrf_delay_ms(100);
    
    if (!max30102_register_read(REG_PART_ID, &val))
    {
        return false;
    }
    if (val != 0x15)
    {
        return false;
    }
    
    // 初始化后进入待机模式，不启动LED
    max30102_register_write(REG_INTR_ENABLE_1, 0x00);
    max30102_register_write(REG_INTR_ENABLE_2, 0x00);
    max30102_register_write(REG_MODE_CONFIG, 0x00); // 待机模式
    
    return true;
}

void MAX30102_StartSensor(void)
{
    // 清空FIFO
    max30102_register_write(REG_FIFO_WR_PTR, 0x00);
    max30102_register_write(REG_FIFO_OVF_CTR, 0x00);
    max30102_register_write(REG_FIFO_RD_PTR, 0x00);
    max30102_register_write(REG_FIFO_CONFIG, 0x4F); // SMP_AVE=4, FIFO_A_FULL=15
    
    // LED电流: 0x24=7.6mA, 0x30=12.5mA, 0x3F=25.4mA
    max30102_register_write(REG_LED1_PA, 0x3F); // Red LED
    max30102_register_write(REG_LED2_PA, 0x3F); // IR LED
    
    // SpO2配置: ADC range=4096, 采样率50Hz, 脉冲宽度411us(18bit)
    max30102_register_write(REG_SPO2_CONFIG, 0x47);
    
    // 进入SpO2模式
    max30102_register_write(REG_MODE_CONFIG, 0x03);
}

void MAX30102_StopSensor(void)
{
    // 进入待机模式，LED关闭
    max30102_register_write(REG_MODE_CONFIG, 0x00);
    max30102_register_write(REG_LED1_PA, 0x00);
    max30102_register_write(REG_LED2_PA, 0x00);
}

bool MAX30102_IsFIFOReady(uint8_t *available)
{
    uint8_t wr_ptr, rd_ptr;
    if (!max30102_register_read(REG_FIFO_WR_PTR, &wr_ptr)) return false;
    if (!max30102_register_read(REG_FIFO_RD_PTR, &rd_ptr)) return false;
    
    *available = (wr_ptr - rd_ptr) & 0x1F;
    return true;
}

bool MAX30102_ReadFIFO(uint32_t *ir_val, uint32_t *red_val)
{
    uint8_t fifo_buf[6] = {0};
    uint8_t reg = REG_FIFO_DATA;
    bool success;
    
    success = twi_master_transfer(MAX30102_WRITE_ADDR, &reg, 1, TWI_DONT_ISSUE_STOP);
    if (!success)
    {
        return false;
    }
    
    success = twi_master_transfer(MAX30102_READ_ADDR, fifo_buf, 6, TWI_ISSUE_STOP);
    if (!success)
    {
        return false;
    }
    
    *red_val = ((uint32_t)fifo_buf[0] << 16) | ((uint32_t)fifo_buf[1] << 8) | fifo_buf[2];
    *red_val &= 0x0003FFFF;
    *ir_val  = ((uint32_t)fifo_buf[3] << 16) | ((uint32_t)fifo_buf[4] << 8) | fifo_buf[5];
    *ir_val  &= 0x0003FFFF;
    
    return true;
}

void MAX30102_ClearFIFO(void)
{
    max30102_register_write(REG_FIFO_WR_PTR, 0x00);
    max30102_register_write(REG_FIFO_OVF_CTR, 0x00);
    max30102_register_write(REG_FIFO_RD_PTR, 0x00);
}

uint8_t MAX30102_ReadReg(uint8_t reg)
{
    uint8_t val = 0xFF;
    max30102_register_read(reg, &val);
    return val;
}
