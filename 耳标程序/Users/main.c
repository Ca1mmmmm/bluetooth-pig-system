#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "nordic_common.h"
#include "nrf.h"
#include "nrf_gpio.h"
#include "nrf_delay.h"
#include "ble_advdata.h"
#include "ble_srv_common.h"
#include "ble_nus.h"
#include "softdevice_handler.h"
#include "app_error.h"
#include "app_timer.h"
#include "nrf_uart.h"
#include "NTC.h"
#include "MPU6050.h"
#include "MAX30102.h"
#include "twi_master.h"
#include "hr_spo2_algorithm.h"
#include "nrf_soc.h"

#define TX_PIN 6

#define IS_SRVC_CHANGED_CHARACT_PRESENT 0
#define DEVICE_NAME                     "nRF51822"

#define PIG_ID                          "000"
#define PIG_STALL_ID                    "YL1010"

#define APP_TIMER_PRESCALER             0
#define APP_TIMER_OP_QUEUE_SIZE         4

#define HR_BUFFER_SIZE 100
#define SENSOR_TIMER_INTERVAL           APP_TIMER_TICKS(10000, APP_TIMER_PRESCALER)

APP_TIMER_DEF(m_sensor_timer_id);

static volatile bool m_sensor_read_flag = false;
static uint32_t m_ir_buffer[HR_BUFFER_SIZE];
static uint32_t m_red_buffer[HR_BUFFER_SIZE];

static uint16_t m_conn_handle = BLE_CONN_HANDLE_INVALID;
static ble_nus_t m_nus;

void advertising_start(void);

static void sensor_timer_handler(void * p_context)
{
    (void)p_context;
    if (m_conn_handle != BLE_CONN_HANDLE_INVALID && m_nus.is_notification_enabled)
    {
        m_sensor_read_flag = true;
    }
}

static void uart_init(void)
{
    nrf_gpio_cfg_output(TX_PIN);
    nrf_gpio_pin_set(TX_PIN);
    nrf_uart_txrx_pins_set(NRF_UART0, TX_PIN, 0xFFFFFFFF);
    nrf_uart_configure(NRF_UART0, NRF_UART_PARITY_EXCLUDED, NRF_UART_HWFC_DISABLED);
    nrf_uart_baudrate_set(NRF_UART0, NRF_UART_BAUDRATE_9600);
    nrf_uart_enable(NRF_UART0);
    nrf_uart_task_trigger(NRF_UART0, NRF_UART_TASK_STARTTX);
}

static void uart_send_str(const char *str)
{
    while (*str) {
        nrf_uart_event_clear(NRF_UART0, NRF_UART_EVENT_TXDRDY);
        nrf_uart_txd_set(NRF_UART0, *str++);
        while (!nrf_uart_event_check(NRF_UART0, NRF_UART_EVENT_TXDRDY));
    }
}

static void uart_send_hex(uint32_t val)
{
    const char hex[] = "0123456789ABCDEF";
    char buf[8];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 4; i++) {
        buf[2 + i] = hex[(val >> (12 - i*4)) & 0xF];
    }
    buf[6] = '\r';
    buf[7] = '\n';
    for (int i = 0; i < 8; i++) {
        nrf_uart_event_clear(NRF_UART0, NRF_UART_EVENT_TXDRDY);
        nrf_uart_txd_set(NRF_UART0, buf[i]);
        while (!nrf_uart_event_check(NRF_UART0, NRF_UART_EVENT_TXDRDY));
    }
}

void assert_nrf_callback(uint16_t line_num, const uint8_t * p_file_name)
{
    uart_send_str("\r\n!!! ASSERT !!!\r\n");
    while(1) {
    }
}

void app_error_handler(uint32_t error_code, uint32_t line_num, const uint8_t * p_file_name)
{
    uart_send_str("\r\n!!! ERROR !!!\r\nCode: ");
    uart_send_hex(error_code);
    while(1) {
    }
}

static void nus_data_handler(ble_nus_t * p_nus, uint8_t * p_data, uint16_t length)
{
    uart_send_str("ESP32: ");
    for (int i = 0; i < length; i++) {
        nrf_uart_event_clear(NRF_UART0, NRF_UART_EVENT_TXDRDY);
        nrf_uart_txd_set(NRF_UART0, p_data[i]);
        while (!nrf_uart_event_check(NRF_UART0, NRF_UART_EVENT_TXDRDY));
    }
    uart_send_str("\r\n");
}

static void on_ble_evt(ble_evt_t * p_ble_evt)
{
    uint32_t err_code;
    
    switch (p_ble_evt->header.evt_id)
    {
        case BLE_GAP_EVT_CONNECTED:
            m_conn_handle = p_ble_evt->evt.gap_evt.conn_handle;
            uart_send_str("\r\n>>> CONNECTED <<<\r\n");
            err_code = app_timer_start(m_sensor_timer_id, SENSOR_TIMER_INTERVAL, NULL);
            if (err_code != NRF_SUCCESS) {
                uart_send_str("ERROR timer start: ");
                uart_send_hex(err_code);
            }
            break;
            
        case BLE_GAP_EVT_DISCONNECTED:
            m_conn_handle = BLE_CONN_HANDLE_INVALID;
            uart_send_str("\r\n>>> DISCONNECTED <<<\r\n");
            app_timer_stop(m_sensor_timer_id);
            advertising_start();
            break;

        case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
            sd_ble_gap_sec_params_reply(m_conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
            break;

        case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST:
            sd_ble_gap_conn_param_update(m_conn_handle, 
                &p_ble_evt->evt.gap_evt.params.conn_param_update_request.conn_params);
            break;

        case BLE_GATTS_EVT_SYS_ATTR_MISSING:
            sd_ble_gatts_sys_attr_set(m_conn_handle, NULL, 0, 0);
            break;

        default:
            break;
    }
}

static void ble_evt_dispatch(ble_evt_t * p_ble_evt)
{
    ble_nus_on_ble_evt(&m_nus, p_ble_evt);
    on_ble_evt(p_ble_evt);
}

static void services_init(void)
{
    uint32_t       err_code;
    ble_nus_init_t nus_init;
    
    memset(&nus_init, 0, sizeof(nus_init));
    nus_init.data_handler = nus_data_handler;
    
    err_code = ble_nus_init(&m_nus, &nus_init);
    if (err_code) {
        uart_send_str("ERROR nus_init: ");
        uart_send_hex(err_code);
    }
}

static void gap_params_init(void)
{
    uint32_t                err_code;
    ble_gap_conn_params_t   gap_conn_params;
    ble_gap_conn_sec_mode_t sec_mode;

    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sec_mode);
    
    err_code = sd_ble_gap_device_name_set(&sec_mode,
                                          (const uint8_t *) DEVICE_NAME,
                                          strlen(DEVICE_NAME));
    if (err_code) {
        uart_send_str("ERROR name: ");
        uart_send_hex(err_code);
    }

    memset(&gap_conn_params, 0, sizeof(gap_conn_params));

    gap_conn_params.min_conn_interval = 320;    // 400ms
    gap_conn_params.max_conn_interval = 640;    // 800ms
    gap_conn_params.slave_latency     = 4;
    gap_conn_params.conn_sup_timeout  = 800;    // 8秒

    err_code = sd_ble_gap_ppcp_set(&gap_conn_params);
    if (err_code) {
        uart_send_str("ERROR ppcp: ");
        uart_send_hex(err_code);
    }
}

static void advertising_init(void)
{
    uint32_t      err_code;
    ble_advdata_t advdata;
    ble_advdata_t scanrsp;
    ble_uuid_t    adv_uuids[] = {{BLE_UUID_NUS_SERVICE, m_nus.uuid_type}};

    memset(&advdata, 0, sizeof(advdata));
    advdata.name_type          = BLE_ADVDATA_FULL_NAME;
    advdata.include_appearance = false;
    advdata.flags              = BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE;
    advdata.uuids_complete.uuid_cnt = 1;
    advdata.uuids_complete.p_uuids  = adv_uuids;

    memset(&scanrsp, 0, sizeof(scanrsp));

    err_code = ble_advdata_set(&advdata, &scanrsp);
    if (err_code) {
        uart_send_str("ERROR advdata: ");
        uart_send_hex(err_code);
    }
}

void advertising_start(void)
{
    uint32_t             err_code;
    ble_gap_adv_params_t adv_params;
    
    memset(&adv_params, 0, sizeof(adv_params));
    
    adv_params.type        = BLE_GAP_ADV_TYPE_ADV_IND;
    adv_params.interval    = 1600;   // 1000ms
    adv_params.timeout     = 3000;   // 3000 * 1.25ms = 3.75秒

    err_code = sd_ble_gap_adv_start(&adv_params);
    if (err_code) {
        uart_send_str("ERROR adv_start: ");
        uart_send_hex(err_code);
    }
}

static void ble_stack_init(void)
{
    uint32_t err_code;
    
    SOFTDEVICE_HANDLER_INIT(NRF_CLOCK_LFCLKSRC_XTAL_20_PPM, NULL);

    ble_enable_params_t ble_enable_params;
    memset(&ble_enable_params, 0, sizeof(ble_enable_params));
    ble_enable_params.gatts_enable_params.service_changed = IS_SRVC_CHANGED_CHARACT_PRESENT;
    err_code = sd_ble_enable(&ble_enable_params);
    if (err_code) {
        uart_send_str("ERROR enable: ");
        uart_send_hex(err_code);
    }
    
    err_code = softdevice_ble_evt_handler_set(ble_evt_dispatch);
    if (err_code) {
        uart_send_str("ERROR handler: ");
        uart_send_hex(err_code);
    }
}

static void ble_send_str(const char *str)
{
    if (m_conn_handle == BLE_CONN_HANDLE_INVALID) {
        return;
    }
    
    uint16_t len = strlen(str);
    if (len == 0) return;
    if (len > 20) len = 20;
    
    ble_gatts_hvx_params_t hvx_params;
    memset(&hvx_params, 0, sizeof(hvx_params));
    hvx_params.handle = m_nus.rx_handles.value_handle;
    hvx_params.p_data = (uint8_t *)str;
    hvx_params.p_len  = &len;
    hvx_params.type   = BLE_GATT_HVX_NOTIFICATION;
    
    uint32_t err_code;
    int retry = 0;
    
    do {
        err_code = sd_ble_gatts_hvx(m_conn_handle, &hvx_params);
        if (err_code == NRF_SUCCESS) {
            uart_send_str("Sent: ");
            uart_send_str(str);
            return;
        } else if (err_code == NRF_ERROR_NO_MEM || err_code == 0x3003 || err_code == 0x3401) {
            for (volatile uint32_t i = 0; i < 300000; i++);
            retry++;
        } else if (err_code == NRF_ERROR_INVALID_LENGTH) {
            len = 20;
            retry++;
        } else {
            uart_send_str("BLE err: ");
            uart_send_hex(err_code);
            uart_send_str("\r\n");
            return;
        }
    } while (retry < 20);
}

static void sensors_init(void)
{
    uart_send_str("Initializing NTC...\r\n");
    
    uart_send_str("Initializing MPU6050...\r\n");
    twi_master_init();
    if (MPU6050_Init()) {
        uart_send_str("  MPU6050 OK\r\n");
        char dbg[32];
        snprintf(dbg, sizeof(dbg), "  AccelConfig:0x%02X\r\n", MPU6050_ReadConfig());
        uart_send_str(dbg);
        
        // 重置滑动窗口
        MPU6050_ResetSlidingWindow();
    } else {
        uart_send_str("  MPU6050 FAIL\r\n");
    }
    
    uart_send_str("Initializing MAX30102...\r\n");
    if (MAX30102_Init()) {
        uart_send_str("  MAX30102 OK\r\n");
        char dbg[32];
        snprintf(dbg, sizeof(dbg), "  PartID:0x%02X\r\n", MAX30102_ReadReg(REG_PART_ID));
        uart_send_str(dbg);
        snprintf(dbg, sizeof(dbg), "  Mode:0x%02X\r\n", MAX30102_ReadReg(REG_MODE_CONFIG));
        uart_send_str(dbg);
        snprintf(dbg, sizeof(dbg), "  LED1:0x%02X\r\n", MAX30102_ReadReg(REG_LED1_PA));
        uart_send_str(dbg);
        snprintf(dbg, sizeof(dbg), "  LED2:0x%02X\r\n", MAX30102_ReadReg(REG_LED2_PA));
        uart_send_str(dbg);
    } else {
        uart_send_str("  MAX30102 FAIL\r\n");
    }
}

static void read_and_send_sensors(void)
{
    char msg[32];
    NTC_Data_t ntc;
    MPU6050_Data_t mpu;
    MPU6050_ProcessedData_t mpu_processed;
    
    // 初始化结构体
    memset(&mpu_processed, 0, sizeof(mpu_processed));
    mpu_processed.accel_total_g = 1.0f;
    mpu_processed.accel_mean = 1.0f;
    mpu_processed.accel_max = 1.0f;

    uint16_t heart_rate = 0;
    uint16_t spo2 = 0;
    
    uart_send_str("--- Reading ---\r\n");
    
    snprintf(msg, sizeof(msg), "PID:%s", PIG_ID);
    ble_send_str(msg);
    
    snprintf(msg, sizeof(msg), "SID:%s", PIG_STALL_ID);
    ble_send_str(msg);
    
    if (NTC_Read(&ntc)) {
        snprintf(msg, sizeof(msg), "NTC:%.1fC ADC:%d", ntc.temperature, ntc.adc_value);
        uart_send_str(msg);
        ble_send_str(msg);
    }
    
    if (MPU6050_Read(&mpu)) {
        // 发送校准参数（用于调试）
        snprintf(msg, sizeof(msg), "CAL:%d,%d,%.0f", 
                 mpu.accel_x, mpu.accel_y, (float)mpu.accel_z);
        ble_send_str(msg);
        
        // 发送原始ADC值（用于调试）
        snprintf(msg, sizeof(msg), "RAW:%d,%d,%d", 
                 mpu.accel_x, mpu.accel_y, mpu.accel_z);
        ble_send_str(msg);
        
        // 处理MPU6050数据
        MPU6050_ProcessData(&mpu, &mpu_processed);
        
        // 发送原始加速度数据
        snprintf(msg, sizeof(msg), "A:%.2f,%.2f,%.2f", 
                 mpu_processed.accel_x_g, mpu_processed.accel_y_g, mpu_processed.accel_z_g);
        ble_send_str(msg);
        
        // 发送合加速度和活动等级
        snprintf(msg, sizeof(msg), "Acc:%.2f L:%d", 
                 mpu_processed.accel_total_g, mpu_processed.activity_level);
        ble_send_str(msg);
        
        // 发送统计数据
        snprintf(msg, sizeof(msg), "Stats:%.2f,%.2f,%.2f", 
                 mpu_processed.accel_mean, mpu_processed.accel_std, mpu_processed.accel_max);
        ble_send_str(msg);
    } else {
        ble_send_str("MPU:Err");
    }
    
    uint8_t part_id = MAX30102_ReadReg(REG_PART_ID);
    
    if (part_id == 0x15) {
        // 启动传感器，LED开启
        MAX30102_StartSensor();
        nrf_delay_ms(400); // 等待信号稳定
        
        memset(m_ir_buffer, 0, sizeof(m_ir_buffer));
        memset(m_red_buffer, 0, sizeof(m_red_buffer));
        
        int valid_samples = 0;
        int timeout_count = 0;
        
        while (valid_samples < HR_BUFFER_SIZE && timeout_count < 600)
        {
            uint8_t available = 0;
            if (MAX30102_IsFIFOReady(&available) && available > 0)
            {
                uint32_t ir_val = 0, red_val = 0;
                if (MAX30102_ReadFIFO(&ir_val, &red_val))
                {
                    m_ir_buffer[valid_samples] = ir_val;
                    m_red_buffer[valid_samples] = red_val;
                    valid_samples++;
                }
            }
            nrf_delay_ms(5);
            timeout_count++;
        }
        
        // 关闭传感器，LED关闭
        MAX30102_StopSensor();
        
        snprintf(msg, sizeof(msg), "Samples:%d", valid_samples);
        uart_send_str(msg);
        ble_send_str(msg);
        
        if (valid_samples >= 30)
        {
            uint32_t ir_max = 0, ir_min = 0xFFFFFFFF;
            uint32_t red_max = 0, red_min = 0xFFFFFFFF;
            for (int i = 0; i < valid_samples; i++) {
                if (m_ir_buffer[i] > ir_max) ir_max = m_ir_buffer[i];
                if (m_ir_buffer[i] < ir_min) ir_min = m_ir_buffer[i];
                if (m_red_buffer[i] > red_max) red_max = m_red_buffer[i];
                if (m_red_buffer[i] < red_min) red_min = m_red_buffer[i];
            }
            snprintf(msg, sizeof(msg), "IR:%lu-%lu R:%lu-%lu", 
                     ir_min, ir_max, red_min, red_max);
            uart_send_str(msg);
            ble_send_str(msg);
            
            if (hr_spo2_process(m_ir_buffer, m_red_buffer, valid_samples, &heart_rate, &spo2))
            {
                snprintf(msg, sizeof(msg), "HR:%dbpm S:%d%%", (int)heart_rate, (int)spo2);
                ble_send_str(msg);
            } else {
                ble_send_str("HR:--dpm S:--%");
            }
        } else {
            ble_send_str("HR:--dpm S:--%");
        }
    } else {
        ble_send_str("MAX:NoDev");
    }
    
    ble_send_str("--- End ---");
    uart_send_str("\r\n");
}

int main(void)
{
    uint32_t err_code;
    
    uart_init();
    uart_send_str("\r\n========================================\r\n");
    uart_send_str("  nRF51822 Sensor Node (S110 + NUS)\r\n");
    uart_send_str("  Device: Test\r\n");
    uart_send_str("  Timer-based sensor reading\r\n");
    uart_send_str("========================================\r\n");
    
    APP_TIMER_INIT(APP_TIMER_PRESCALER, APP_TIMER_OP_QUEUE_SIZE, false);
    
    err_code = app_timer_create(&m_sensor_timer_id, APP_TIMER_MODE_REPEATED, sensor_timer_handler);
    if (err_code != NRF_SUCCESS) {
        uart_send_str("ERROR timer create: ");
        uart_send_hex(err_code);
    }
    
    uart_send_str("Initializing sensors...\r\n");
    sensors_init();
    
    uart_send_str("Initializing BLE...\r\n");
    ble_stack_init();
    
    uart_send_str("Initializing services...\r\n");
    services_init();
    
    uart_send_str("Initializing GAP...\r\n");
    gap_params_init();
    
    uart_send_str("Initializing advertising...\r\n");
    advertising_init();
    
    uart_send_str("Starting advertising...\r\n");
    advertising_start();
    
    uart_send_str("========================================\r\n");
    uart_send_str("  Ready! Device: nRF51822\r\n");
    uart_send_str("  Timer interval: 5 seconds\r\n");
    uart_send_str("========================================\r\n");
    
    for (;;)
    {
        if (m_sensor_read_flag)
        {
            m_sensor_read_flag = false;
            read_and_send_sensors();
        }
        __WFI();
    }
}
