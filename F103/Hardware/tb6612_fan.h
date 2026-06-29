#ifndef TB6612_FAN_H
#define TB6612_FAN_H

#include <stdint.h>

/*
 * 东芝 TB6612FNG：单路直流电机（MA），PWM 调速 + 固定转向。
 *
 * 默认接线（与本工程 OLED / 红外一致）：
 *   PWMA  -> TIM2_CH1 / PA0（约 20kHz）
 *   AIN1  -> PB1 高、AIN2 -> PB12 低 = 正转（调换宏或接线可反转）
 *
 * 本工程同端口其它功能（勿短接冲突）：
 *   PA1 对射红外 IN；PB6/PB7 OLED 软件 I2C；PA2/PA3 超声；PA4 LDR；PA6 舵机；PA8 LED；PA9/10 ESP8266
 *   PB0 DHT11；PB12 TB6612 AIN2；PB10/11 USART3 TTS
 *
 * 注意：PA0 作 PWM 时为复用推挽，不可再作为对射红外输入；红外必须用 PA1。
 *       PB12 与语音模块 BUSY 二选一——默认 TTS_USE_BUSY_PIN=0 不接 BUSY，PB12 可作 AIN2。
 *       若将 TTS_USE_BUSY_PIN 改为 1，须把 LU6288 的 BUSY 改接到其它脚并同步改 tts_lu6288.c。
 *
 *   STBY  -> 3.3V/VCC；VM / MA± 按模块说明。
 *
 * 速度 0%：AIN1=AIN2=0，电机关断（滑行）。
 */
#ifndef TB6612_TIM
#define TB6612_TIM              TIM2
#endif
#ifndef TB6612_TIM_RCC
#define TB6612_TIM_RCC          RCC_APB1Periph_TIM2
#endif
#ifndef TB6612_PWM_GPIO_PORT
#define TB6612_PWM_GPIO_PORT    GPIOA
#endif
#ifndef TB6612_PWM_GPIO_PIN
#define TB6612_PWM_GPIO_PIN     GPIO_Pin_0
#endif
#ifndef TB6612_PWM_GPIO_RCC
#define TB6612_PWM_GPIO_RCC     RCC_APB2Periph_GPIOA
#endif
#ifndef TB6612_AIN1_PORT
#define TB6612_AIN1_PORT        GPIOB
#endif
#ifndef TB6612_AIN1_PIN
#define TB6612_AIN1_PIN         GPIO_Pin_1
#endif
#ifndef TB6612_AIN2_PORT
#define TB6612_AIN2_PORT        GPIOB
#endif
#ifndef TB6612_AIN2_PIN
#define TB6612_AIN2_PIN         GPIO_Pin_12
#endif
#ifndef TB6612_DIR_GPIO_RCC
#define TB6612_DIR_GPIO_RCC     RCC_APB2Periph_GPIOB
#endif
#ifndef TB6612_PWM_HZ
#define TB6612_PWM_HZ           20000U
#endif

void TB6612_Fan_Init(void);
/* duty 0..100；内部钳位 */
void TB6612_Fan_SetSpeedPercent(uint8_t percent);

#endif
