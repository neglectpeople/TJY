#ifndef DHT11_H
#define DHT11_H

#include <stdint.h>

/*
 * DHT11 单总线 DATA，默认 PB0（与 I2C1、USART3 脚分开）。
 * 需要模块与 MCU 共地；DATA 建议 4.7k 上拉到 3.3V（模块常已带）。
 */
#ifndef DHT11_GPIO_PORT
#define DHT11_GPIO_PORT		GPIOB
#endif
#ifndef DHT11_GPIO_PIN
#define DHT11_GPIO_PIN		GPIO_Pin_0
#endif
#ifndef DHT11_GPIO_RCC
#define DHT11_GPIO_RCC		RCC_APB2Periph_GPIOB
#endif

void DHT11_Init(void);
/* 成功返回 0；两次读取建议间隔 >= 1s */
int DHT11_Read(float *rh_pct, float *temp_c);

/* 上一次失败诊断：stage 含义见 usart3_dbg 打印；bit_idx 非负表示在第几位超时 */
void DHT11_LastDiag(int *stage, int *bit_idx, uint8_t raw[5]);

#endif
