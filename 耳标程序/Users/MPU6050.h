#ifndef __MPU6050_H
#define __MPU6050_H

#include <stdint.h>
#include <stdbool.h>

#define MPU6050_ADDRESS     0x68

#define MPU6050_PWR_MGMT_1      0x6B
#define MPU6050_PWR_MGMT_2      0x6C
#define MPU6050_SMPLRT_DIV      0x19
#define MPU6050_CONFIG          0x1A
#define MPU6050_GYRO_CONFIG     0x1B
#define MPU6050_ACCEL_CONFIG    0x1C
#define MPU6050_ACCEL_XOUT_H    0x3B
#define MPU6050_ACCEL_XOUT_L    0x3C
#define MPU6050_ACCEL_YOUT_H    0x3D
#define MPU6050_ACCEL_YOUT_L    0x3E
#define MPU6050_ACCEL_ZOUT_H    0x3F
#define MPU6050_ACCEL_ZOUT_L    0x40
#define MPU6050_TEMP_OUT_H      0x41
#define MPU6050_TEMP_OUT_L      0x42
#define MPU6050_GYRO_XOUT_H     0x43
#define MPU6050_GYRO_XOUT_L     0x44
#define MPU6050_GYRO_YOUT_H     0x45
#define MPU6050_GYRO_YOUT_L     0x46
#define MPU6050_GYRO_ZOUT_H     0x47
#define MPU6050_GYRO_ZOUT_L     0x48
#define MPU6050_WHO_AM_I        0x75

#define MPU6050_GYRO_FS_250     0x00
#define MPU6050_GYRO_FS_500     0x08
#define MPU6050_GYRO_FS_1000    0x10
#define MPU6050_GYRO_FS_2000    0x18

#define MPU6050_ACCEL_FS_2      0x00
#define MPU6050_ACCEL_FS_4      0x08
#define MPU6050_ACCEL_FS_8      0x10
#define MPU6050_ACCEL_FS_16     0x18

typedef struct
{
    int16_t accel_x;
    int16_t accel_y;
    int16_t accel_z;
} MPU6050_Data_t;

typedef struct
{
    float accel_x_g;
    float accel_y_g;
    float accel_z_g;
    float accel_total_g;
    float accel_mean;
    float accel_std;
    float accel_max;
    uint8_t activity_level;
} MPU6050_ProcessedData_t;

bool MPU6050_Init(void);
bool MPU6050_Read(MPU6050_Data_t *data);
uint8_t MPU6050_ReadConfig(void);
void MPU6050_ProcessData(MPU6050_Data_t *raw_data, MPU6050_ProcessedData_t *processed_data);
void MPU6050_UpdateSlidingWindow(MPU6050_ProcessedData_t *processed_data);
void MPU6050_ResetSlidingWindow(void);

#endif
