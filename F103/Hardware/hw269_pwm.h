#ifndef HW269_PWM_H
#define HW269_PWM_H

#include <stdint.h>

/*
 * HW-269 3W LED module dimming:
 *   default PWM pin = TIM1_CH1 / PA8
 *   default PWM frequency = 1kHz
 *   signal is assumed active-high
 *
 * Power the module from its proper supply path; only feed its PWM/EN input
 * from the MCU pin, and keep GND common with the STM32.
 */
#ifndef HW269_TIM
#define HW269_TIM               TIM1
#endif
#ifndef HW269_TIM_RCC
#define HW269_TIM_RCC           RCC_APB2Periph_TIM1
#endif
#ifndef HW269_GPIO_PORT
#define HW269_GPIO_PORT         GPIOA
#endif
#ifndef HW269_GPIO_PIN
#define HW269_GPIO_PIN          GPIO_Pin_8
#endif
#ifndef HW269_GPIO_RCC
#define HW269_GPIO_RCC          RCC_APB2Periph_GPIOA
#endif
#ifndef HW269_PWM_HZ
#define HW269_PWM_HZ            1000U
#endif

void HW269_Init(void);
void HW269_SetBrightnessPercent(uint8_t percent);

#endif
