#include "Serial.h"
#include <stdio.h>
#include <stdarg.h>
#include "nrf_uart.h"
#include "nrf_gpio.h"
#include "nrf_delay.h"

#define SERIAL_TX_PIN  6
#define SERIAL_RX_PIN  5
#define SERIAL_BAUDRATE NRF_UART_BAUDRATE_9600

void Serial_Init(void)
{
    nrf_gpio_cfg_output(SERIAL_TX_PIN);
    nrf_gpio_pin_set(SERIAL_TX_PIN);
    
    nrf_gpio_cfg_input(SERIAL_RX_PIN, NRF_GPIO_PIN_NOPULL);
    
    nrf_uart_txrx_pins_set(NRF_UART0, SERIAL_TX_PIN, SERIAL_RX_PIN);
    nrf_uart_configure(NRF_UART0, NRF_UART_PARITY_EXCLUDED, NRF_UART_HWFC_DISABLED);
    nrf_uart_baudrate_set(NRF_UART0, SERIAL_BAUDRATE);
    nrf_uart_enable(NRF_UART0);
    
    nrf_uart_task_trigger(NRF_UART0, NRF_UART_TASK_STARTTX);
}

void Serial_SendByte(uint8_t Byte)
{
    nrf_uart_event_clear(NRF_UART0, NRF_UART_EVENT_TXDRDY);
    nrf_uart_txd_set(NRF_UART0, Byte);
    while(!nrf_uart_event_check(NRF_UART0, NRF_UART_EVENT_TXDRDY));
}

void Serial_SendArray(uint8_t *Array, uint16_t Length)
{
    uint16_t i;
    for (i = 0; i < Length; i ++)
    {
        Serial_SendByte(Array[i]);
    }
}

void Serial_SendString(char *String)
{
    uint8_t i;
    for (i = 0; String[i] != '\0'; i ++)
    {
        Serial_SendByte(String[i]);
    }
}

static uint32_t Serial_Pow(uint32_t X, uint32_t Y)
{
    uint32_t Result = 1;
    while (Y --)
    {
        Result *= X;
    }
    return Result;
}

void Serial_SendNumber(uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i ++)
    {
        Serial_SendByte(Number / Serial_Pow(10, Length - i - 1) % 10 + '0');
    }
}

void Serial_Printf(char *format, ...)
{
    char String[100];
    va_list arg;
    va_start(arg, format);
    vsprintf(String, format, arg);
    va_end(arg);
    Serial_SendString(String);
}
