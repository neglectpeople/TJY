#ifndef ESP8266_UART_H
#define ESP8266_UART_H

#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"

/*
 * ESP8266-01S AT 命令接口（USART1：PA9=TX→模块 RX，PA10=RX←模块 TX，115200 8N1）。
 * 所有 AT 经 Esp8266_SendStr 从 USART1（PA9）发出。
 */
#ifndef ESP_MIRROR_USART1_TO_USART3
#define ESP_MIRROR_USART1_TO_USART3	0
#endif

void Esp8266_UartInit(void);
void Esp8266_UartInitBaud(uint32_t baud);
void Esp8266_SendByte(uint8_t b);
void Esp8266_SendBytes(const uint8_t *p, size_t n);
void Esp8266_SendStr(const char *s);
void Esp8266_UartDrainMs(uint32_t ms);
int Esp8266_RecvLine(char *buf, size_t cap, uint32_t timeout_ms);
int Esp8266_RecvByte(uint8_t *c, uint32_t timeout_ms);
void Esp8266_DebugTxPatternOnPa9(void);
uint32_t Esp8266_RxDropped(void);
void Esp8266_SetRxNotifyTask(TaskHandle_t task);

#endif
