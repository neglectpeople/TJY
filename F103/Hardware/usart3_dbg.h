#ifndef USART3_DBG_H
#define USART3_DBG_H

#include <stdint.h>

/*
 * USART3 调试：默认 PB10=TX，PB11=RX，115200 8N1（与 I2C1、DHT11 脚分开）。
 */
void USART3_DBG_Init(void);
void USART3_SendByte(uint8_t b);
void USART3_SendStr(const char *s);
void USART3_PrintHex8(uint8_t v);

#endif
