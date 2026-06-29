#ifndef HCSR04_H
#define HCSR04_H

#include <stdint.h>

/*
 * HC-SR04：Trig 发 ≥10μs 高脉冲，Echo 高电平宽度与距离成正比。
 * 默认 **PA2=Trig（推挽输出）**、**PA3=Echo（浮空输入）**。
 *
 * 距离 cm ≈ 高电平时间(μs) / 58（声速与往返）。
 *
 * 注意：多数 HC-SR04 的 Echo 为 **5V 电平**，接 3.3V MCU 请在 Echo 上加分压或选 3.3V 兼容模块，避免损坏引脚。
 *
 * 宏可改脚：HCSR04_TRIG_GPIO_*、HCSR04_ECHO_GPIO_*。
 */
#ifndef HCSR04_TRIG_GPIO_PORT
#define HCSR04_TRIG_GPIO_PORT	GPIOA
#endif
#ifndef HCSR04_TRIG_GPIO_PIN
#define HCSR04_TRIG_GPIO_PIN	GPIO_Pin_2
#endif
#ifndef HCSR04_TRIG_GPIO_RCC
#define HCSR04_TRIG_GPIO_RCC	RCC_APB2Periph_GPIOA
#endif

#ifndef HCSR04_ECHO_GPIO_PORT
#define HCSR04_ECHO_GPIO_PORT	GPIOA
#endif
#ifndef HCSR04_ECHO_GPIO_PIN
#define HCSR04_ECHO_GPIO_PIN	GPIO_Pin_3
#endif
#ifndef HCSR04_ECHO_GPIO_RCC
#define HCSR04_ECHO_GPIO_RCC	RCC_APB2Periph_GPIOA
#endif

void Hcsr04_Init(void);
/* 成功返回 0，*out_cm 为厘米（约 2～400）；超时/异常返回 -1 */
int Hcsr04_ReadCm(uint16_t *out_cm);

#endif
