#ifndef SG90_PWM_H
#define SG90_PWM_H

/*
 * SG90 舵机：**50Hz PWM**，脉宽约 **1ms～2ms** 对应 **0°～180°**（中位约 1.5ms）。
 *
 * 默认 **TIM3 通道 1 → PA6**（复用推挽），信号线接舵机 **信号（橙/黄）**；
 * 舵机 **VCC 建议 5V**（红），**GND 与 MCU 共地**（棕）。勿从 3.3V 引脚取舵机电源电流。
 *
 * 改脚：宏 SG90_TIM / SG90_TIM_CH / SG90_GPIO_*（需同步改 sg90_pwm.c 里 TIM_OCxInit）。
 */
#ifndef SG90_TIM
#define SG90_TIM		TIM3
#endif
#ifndef SG90_TIM_RCC
#define SG90_TIM_RCC		RCC_APB1Periph_TIM3
#endif
#ifndef SG90_GPIO_PORT
#define SG90_GPIO_PORT		GPIOA
#endif
#ifndef SG90_GPIO_PIN
#define SG90_GPIO_PIN		GPIO_Pin_6
#endif
#ifndef SG90_GPIO_RCC
#define SG90_GPIO_RCC		RCC_APB2Periph_GPIOA
#endif

void SG90_Init(void);
/* 角度 0～180；超出则钳位 */
void SG90_SetAngleDegrees(int degrees);
/* 直接设脉宽 微秒，典型 1000～2000，可扩到 500～2500 微调行程 */
void SG90_SetPulseUs(unsigned pulse_us);

#endif
