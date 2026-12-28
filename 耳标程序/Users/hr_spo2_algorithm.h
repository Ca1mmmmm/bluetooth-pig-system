#ifndef __HR_SPO2_ALGORITHM_H
#define __HR_SPO2_ALGORITHM_H

#include <stdint.h>

#define HR_SAMPLE_RATE      50
#define HR_BUFFER_SIZE      100

void hr_spo2_init(void);
uint8_t hr_spo2_process(uint32_t *ir_buffer, uint32_t *red_buffer, uint16_t buffer_len,
                        uint16_t *heart_rate, uint16_t *spo2);

#endif
