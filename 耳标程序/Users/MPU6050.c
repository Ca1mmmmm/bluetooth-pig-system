#include "MPU6050.h"
#include "twi_master.h"
#include "nrf_delay.h"
#include <math.h>
#include <stdlib.h>

#define MPU6050_WRITE_ADDR  ((MPU6050_ADDRESS << 1))
#define MPU6050_READ_ADDR   ((MPU6050_ADDRESS << 1) | TWI_READ_BIT)

static bool mpu6050_register_write(uint8_t reg, uint8_t value)
{
    uint8_t data[2];
    data[0] = reg;
    data[1] = value;
    return twi_master_transfer(MPU6050_WRITE_ADDR, data, 2, TWI_ISSUE_STOP);
}

static bool mpu6050_register_read(uint8_t reg, uint8_t *value, uint8_t length)
{
    bool success;
    success = twi_master_transfer(MPU6050_WRITE_ADDR, &reg, 1, TWI_DONT_ISSUE_STOP);
    if (success)
    {
        success = twi_master_transfer(MPU6050_READ_ADDR, value, length, TWI_ISSUE_STOP);
    }
    return success;
}

bool MPU6050_Init(void)
{
    uint8_t who_am_i;
    
    if (!twi_master_init())
    {
        return false;
    }
    
    // 复位MPU6050
    if (!mpu6050_register_write(MPU6050_PWR_MGMT_1, 0x80))
    {
        return false;
    }
    nrf_delay_ms(100);
    
    // 唤醒MPU6050
    if (!mpu6050_register_write(MPU6050_PWR_MGMT_1, 0x00))
    {
        return false;
    }
    nrf_delay_ms(100);
    
    // 读取WHO_AM_I寄存器
    if (!mpu6050_register_read(MPU6050_WHO_AM_I, &who_am_i, 1))
    {
        return false;
    }
    
    if (who_am_i != 0x68)
    {
        return false;
    }
    
    // 设置采样率
    if (!mpu6050_register_write(MPU6050_SMPLRT_DIV, 0x07))
    {
        return false;
    }
    
    // 设置配置
    if (!mpu6050_register_write(MPU6050_CONFIG, 0x00))
    {
        return false;
    }
    
    // 启用加速度计和陀螺仪
    if (!mpu6050_register_write(MPU6050_PWR_MGMT_2, 0x00))
    {
        return false;
    }
    
    // 设置陀螺仪量程
    if (!mpu6050_register_write(MPU6050_GYRO_CONFIG, MPU6050_GYRO_FS_250))
    {
        return false;
    }
    
    // 设置加速度计量程
    if (!mpu6050_register_write(MPU6050_ACCEL_CONFIG, MPU6050_ACCEL_FS_2))
    {
        return false;
    }
    
    return true;
}

uint8_t MPU6050_ReadConfig(void)
{
    uint8_t config;
    if (mpu6050_register_read(MPU6050_ACCEL_CONFIG, &config, 1))
    {
        return config;
    }
    return 0xFF;
}

bool MPU6050_Read(MPU6050_Data_t *data)
{
    uint8_t buffer[14];
    
    // 一次性读取所有传感器数据
    if (!mpu6050_register_read(MPU6050_ACCEL_XOUT_H, buffer, 14)) return false;
    
    // 解析加速度数据
    data->accel_x = (int16_t)((buffer[0] << 8) | buffer[1]);
    data->accel_y = (int16_t)((buffer[2] << 8) | buffer[3]);
    data->accel_z = (int16_t)((buffer[4] << 8) | buffer[5]);
    
    // 数据有效性检查：加速度值应在合理范围内（±16384）
    if (abs(data->accel_x) > 32767 || abs(data->accel_y) > 32767 || abs(data->accel_z) > 32767)
    {
        return false;
    }
    
    return true;
}

// 滑动窗口大小
#define WINDOW_SIZE 10

// 滑动窗口数据
static float accel_window[WINDOW_SIZE];
static uint8_t window_index = 0;
static bool window_filled = false;

// 低通滤波系数
#define LOW_PASS_ALPHA 0.15f

// 校准参数
static float accel_scale_x = 19384.0f;  // X轴灵敏度（±2g量程）
static float accel_scale_y = 14384.0f;  // Y轴灵敏度（±2g量程）
static float accel_scale_z = 19384.0f;  // Z轴灵敏度（±2g量程）
static int16_t accel_offset_x = 0;
static int16_t accel_offset_y = 0;
static int16_t accel_offset_z = 0;

// 上一次的加速度值（用于低通滤波）
static float last_accel_x_g = 0.0f;
static float last_accel_y_g = 0.0f;
static float last_accel_z_g = 0.0f;
static float last_accel_total_g = 1.0f;
static bool first_read = true;

void MPU6050_ProcessData(MPU6050_Data_t *raw_data, MPU6050_ProcessedData_t *processed_data)
{
    // 应用校准参数
    int16_t calibrated_x = raw_data->accel_x - accel_offset_x;
    int16_t calibrated_y = raw_data->accel_y - accel_offset_y;
    int16_t calibrated_z = raw_data->accel_z - accel_offset_z;
    
    // 单位转换：原始值到g（使用每轴独立灵敏度）
    float accel_x_g = (float)calibrated_x / accel_scale_x;
    float accel_y_g = (float)calibrated_y / accel_scale_y;
    float accel_z_g = (float)calibrated_z / accel_scale_z;
    
    // 第一次读取时不进行低通滤波，直接使用原始数据初始化
    if (!first_read)
    {
        // 一阶低通滤波
        accel_x_g = LOW_PASS_ALPHA * last_accel_x_g + (1.0f - LOW_PASS_ALPHA) * accel_x_g;
        accel_y_g = LOW_PASS_ALPHA * last_accel_y_g + (1.0f - LOW_PASS_ALPHA) * accel_y_g;
        accel_z_g = LOW_PASS_ALPHA * last_accel_z_g + (1.0f - LOW_PASS_ALPHA) * accel_z_g;
    }
    
    // 更新上一次的加速度值
    last_accel_x_g = accel_x_g;
    last_accel_y_g = accel_y_g;
    last_accel_z_g = accel_z_g;
    
    // 计算合加速度
    float accel_total_g = sqrt(accel_x_g * accel_x_g + accel_y_g * accel_y_g + accel_z_g * accel_z_g);
    
    // 第一次读取时，直接使用计算值，不进行过滤
    if (first_read)
    {
        last_accel_total_g = accel_total_g;
        first_read = false;
    }
    else
    {
        // 异常值检查：确保合加速度为正数且在合理范围内
        if (accel_total_g < 0.1f || accel_total_g > 10.0f)
        {
            accel_total_g = last_accel_total_g;
        }
        // 阈值过滤：合加速度变化小于0.05g视为静止，保持上一次的值
        else if (fabs(accel_total_g - last_accel_total_g) < 0.05f)
        {
            accel_total_g = last_accel_total_g;
        }
        // 异常值剔除：合加速度超过3g视为异常，设为3g
        else if (accel_total_g > 3.0f)
        {
            accel_total_g = 3.0f;
        }
        
        // 更新上一次的合加速度值
        last_accel_total_g = accel_total_g;
    }
    
    // 填充处理后的数据
    processed_data->accel_x_g = accel_x_g;
    processed_data->accel_y_g = accel_y_g;
    processed_data->accel_z_g = accel_z_g;
    processed_data->accel_total_g = accel_total_g;
    
    // 更新滑动窗口
    MPU6050_UpdateSlidingWindow(processed_data);
    
    // 计算活动等级
    if (processed_data->accel_total_g < 1.1f)
    {
        processed_data->activity_level = 0; // 静止
    }
    else if (processed_data->accel_total_g < 1.3f)
    {
        processed_data->activity_level = 1; // 轻度活动
    }
    else if (processed_data->accel_total_g < 1.6f)
    {
        processed_data->activity_level = 2; // 中度活动
    }
    else if (processed_data->accel_total_g >= 1.6f)
    {
        processed_data->activity_level = 3; // 剧烈活动
    }
}

void MPU6050_UpdateSlidingWindow(MPU6050_ProcessedData_t *processed_data)
{
    // 更新滑动窗口，只存储有效的合加速度值
    if (processed_data->accel_total_g >= 0.1f && processed_data->accel_total_g <= 3.0f)
    {
        accel_window[window_index] = processed_data->accel_total_g;
    }
    window_index = (window_index + 1) % WINDOW_SIZE;
    
    if (!window_filled && window_index == 0)
    {
        window_filled = true;
    }
    
    // 计算统计值
    float sum = 0.0f;
    float sum_sq = 0.0f;
    float max_val = 0.0f;
    uint8_t count = window_filled ? WINDOW_SIZE : window_index;
    
    for (uint8_t i = 0; i < count; i++)
    {
        float val = accel_window[i];
        sum += val;
        sum_sq += val * val;
        if (val > max_val)
        {
            max_val = val;
        }
    }
    
    // 计算均值
    float mean = sum / count;
    
    // 计算标准差
    float variance = (sum_sq / count) - (mean * mean);
    // 确保方差非负
    if (variance < 0) variance = 0;
    float std = sqrt(variance);
    
    // 填充统计值
    processed_data->accel_mean = mean;
    processed_data->accel_std = std;
    processed_data->accel_max = max_val;
}

void MPU6050_ResetSlidingWindow(void)
{
    for (uint8_t i = 0; i < WINDOW_SIZE; i++)
    {
        accel_window[i] = 1.0f;
    }
    window_index = 0;
    window_filled = false;
    
    // 重置低通滤波的历史值
    last_accel_x_g = 0.0f;
    last_accel_y_g = 0.0f;
    last_accel_z_g = 0.0f;
    last_accel_total_g = 1.0f;
    
    // 重置第一次读取标志
    first_read = true;
}
