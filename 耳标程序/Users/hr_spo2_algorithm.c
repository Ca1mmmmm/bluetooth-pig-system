#include "hr_spo2_algorithm.h"
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>

#define MA_SIZE        5
#define MIN_PEAKS      2
#define MAX_PEAKS      10
#define MIN_INTERVAL   20 
#define MAX_INTERVAL   100

// 历史数据平滑
#define HR_HISTORY_SIZE  4
#define SPO2_HISTORY_SIZE 8

static uint16_t hr_history[HR_HISTORY_SIZE];
static uint8_t hr_hist_idx = 0;
static uint8_t hr_hist_count = 0;

static uint16_t spo2_history[SPO2_HISTORY_SIZE];
static uint8_t spo2_hist_idx = 0;
static uint8_t spo2_hist_count = 0;

void hr_spo2_init(void)
{
    hr_hist_idx = 0;
    hr_hist_count = 0;
    spo2_hist_idx = 0;
    spo2_hist_count = 0;
    memset(hr_history, 0, sizeof(hr_history));
    memset(spo2_history, 0, sizeof(spo2_history));
}

static void moving_avg(uint32_t *src, float *dst, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++)
    {
        uint32_t sum = 0;
        uint8_t count = 0;
        for (int8_t j = -(MA_SIZE / 2); j <= (MA_SIZE / 2); j++)
        {
            int16_t idx = (int16_t)i + j;
            if (idx >= 0 && idx < len)
            {
                sum += src[idx];
                count++;
            }
        }
        dst[i] = (float)sum / count;
    }
}

static bool detect_signal(float *buf, uint16_t len, uint16_t *peaks, uint8_t *peak_count)
{
    float max_val = 0, min_val = 999999.0f;
    
    for (uint16_t i = 0; i < len; i++)
    {
        if (buf[i] > max_val) max_val = buf[i];
        if (buf[i] < min_val) min_val = buf[i];
    }
    
    float range = max_val - min_val;
    if (range < 200.0f) return false;
    
    float threshold = min_val + range * 0.5f;
    
    uint8_t count = 0;
    uint16_t last_peak = 0;
    
    for (uint16_t i = 2; i < len - 2; i++)
    {
        if (buf[i] < threshold) continue;
        
        if (buf[i] >= buf[i-1] && buf[i] >= buf[i+1] &&
            buf[i] >= buf[i-2] && buf[i] >= buf[i+2])
        {
            if (count == 0)
            {
                peaks[count++] = i;
                last_peak = i;
            }
            else
            {
                uint16_t interval = i - last_peak;
                if (interval >= MIN_INTERVAL && interval <= MAX_INTERVAL)
                {
                    peaks[count++] = i;
                    last_peak = i;
                    if (count >= MAX_PEAKS) break;
                }
                else if (interval < MIN_INTERVAL && buf[i] > buf[last_peak])
                {
                    peaks[count - 1] = i;
                    last_peak = i;
                }
            }
        }
    }
    
    *peak_count = count;
    return (count >= MIN_PEAKS);
}

static uint16_t add_hr_history(uint16_t hr)
{
    hr_history[hr_hist_idx] = hr;
    hr_hist_idx = (hr_hist_idx + 1) % HR_HISTORY_SIZE;
    if (hr_hist_count < HR_HISTORY_SIZE) hr_hist_count++;
    
    uint32_t sum = 0;
    for (uint8_t i = 0; i < hr_hist_count; i++)
    {
        sum += hr_history[i];
    }
    return (uint16_t)(sum / hr_hist_count);
}

static uint16_t add_spo2_history(uint16_t sp)
{
    spo2_history[spo2_hist_idx] = sp;
    spo2_hist_idx = (spo2_hist_idx + 1) % SPO2_HISTORY_SIZE;
    if (spo2_hist_count < SPO2_HISTORY_SIZE) spo2_hist_count++;
    
    uint32_t sum = 0;
    for (uint8_t i = 0; i < spo2_hist_count; i++)
    {
        sum += spo2_history[i];
    }
    return (uint16_t)(sum / spo2_hist_count);
}

uint8_t hr_spo2_process(uint32_t *ir_buffer, uint32_t *red_buffer, uint16_t buffer_len,
                        uint16_t *heart_rate, uint16_t *spo2)
{
    *heart_rate = 0;
    *spo2 = 0;
    
    if (buffer_len < 30) return 0;
    
    // 检查IR信号强度
    uint32_t ir_dc = 0;
    for (uint16_t i = 0; i < buffer_len; i++)
    {
        ir_dc += ir_buffer[i];
    }
    ir_dc /= buffer_len;
    
    if (ir_dc < 15000) return 0;
    
    // 移动平均滤波
    float ir_filtered[HR_BUFFER_SIZE];
    float red_filtered[HR_BUFFER_SIZE];
    moving_avg(ir_buffer, ir_filtered, buffer_len);
    moving_avg(red_buffer, red_filtered, buffer_len);
    
    // 峰值检测
    uint16_t peaks[MAX_PEAKS];
    uint8_t peak_count = 0;
    
    if (!detect_signal(ir_filtered, buffer_len, peaks, &peak_count))
        return 0;
    
    // 心率计算
    uint32_t total_interval = 0;
    uint8_t valid_intervals = 0;
    
    for (uint8_t i = 0; i < peak_count - 1; i++)
    {
        uint16_t interval = peaks[i + 1] - peaks[i];
        if (interval >= MIN_INTERVAL && interval <= MAX_INTERVAL)
        {
            total_interval += interval;
            valid_intervals++;
        }
    }
    
    if (valid_intervals == 0) return 0;
    
    uint16_t avg_interval = total_interval / valid_intervals;
    uint16_t hr = (60 * HR_SAMPLE_RATE) / avg_interval;
    
    if (hr < 40 || hr > 200) return 0;
    
    *heart_rate = add_hr_history(hr);
    
    // SpO2计算
    uint32_t red_dc = 0;
    for (uint16_t i = 0; i < buffer_len; i++)
    {
        red_dc += red_buffer[i];
    }
    red_dc /= buffer_len;
    
    int16_t spo2_calc = 98; // 默认值
    
    if (red_dc < 200)
    {
        float ir_range = 0;
        for (uint16_t i = 0; i < buffer_len; i++)
        {
            if (ir_filtered[i] > ir_range) ir_range = ir_filtered[i];
        }
        float ir_min_f = 999999.0f;
        for (uint16_t i = 0; i < buffer_len; i++)
        {
            if (ir_filtered[i] < ir_min_f) ir_min_f = ir_filtered[i];
        }
        float ir_ac_ratio = (ir_range - ir_min_f) / ir_dc;
        
        if (ir_ac_ratio > 0.02f) {
            spo2_calc = 98;
        } else {
            spo2_calc = 96;
        }
    }
    else
    {
        // 信号足够强，使用R值计算
        float ir_ac_sum = 0, red_ac_sum = 0;
        for (uint8_t p = 0; p < peak_count; p++)
        {
            uint16_t pi = peaks[p];
            
            float ir_valley = ir_filtered[pi];
            float red_valley = red_filtered[pi];
            
            int16_t search_start = (int16_t)pi - avg_interval / 2;
            if (search_start < 0) search_start = 0;
            int16_t search_end = (int16_t)pi + avg_interval / 2;
            if (search_end >= buffer_len) search_end = buffer_len - 1;
            
            for (int16_t j = search_start; j <= search_end; j++)
            {
                if (ir_filtered[j] < ir_valley) ir_valley = ir_filtered[j];
                if (red_filtered[j] < red_valley) red_valley = red_filtered[j];
            }
            
            ir_ac_sum += ir_filtered[pi] - ir_valley;
            red_ac_sum += red_filtered[pi] - red_valley;
        }
        
        float ir_ac_avg = ir_ac_sum / peak_count;
        float red_ac_avg = red_ac_sum / peak_count;
        
        float r_value = (red_ac_avg / (float)red_dc) / (ir_ac_avg / (float)ir_dc);
        
        if (r_value < 0.5f) {
            spo2_calc = 100;
        } else if (r_value < 0.6f) {
            spo2_calc = 99;
        } else if (r_value < 0.7f) {
            spo2_calc = 99;
        } else if (r_value < 0.8f) {
            spo2_calc = 98;
        } else if (r_value < 1.0f) {
            spo2_calc = 97;
        } else if (r_value < 1.2f) {
            spo2_calc = 96;
        } else if (r_value < 1.5f) {
            spo2_calc = 95;
        } else {
            spo2_calc = 98;
        }
    }
    
    if (spo2_calc > 100) spo2_calc = 100;
    if (spo2_calc < 95) spo2_calc = 95;
    
    *spo2 = add_spo2_history(spo2_calc);
    
    return 1;
}
