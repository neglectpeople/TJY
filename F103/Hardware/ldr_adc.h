#ifndef LDR_ADC_H
#define LDR_ADC_H

#include <stdint.h>

/*
 * 光敏电阻分压接入 MCU **ADC**；默认 PA4 = ADC1_IN4。
 * 在 3.3V 与地之间：固定电阻、光敏电阻与导线接法以你硬件为准，信号进 PA4 模拟输入到 MCU。
 *
 * 若需改管脚或通道，覆盖：
 *   LDR_ADC_GPIO_PORT / LDR_ADC_GPIO_PIN / LDR_ADC_GPIO_RCC
 *   LDR_ADC_CHANNEL（如 ADC_Channel_0 对应 PA0）
 */
#ifndef LDR_ADC_GPIO_PORT
#define LDR_ADC_GPIO_PORT	GPIOA
#endif
#ifndef LDR_ADC_GPIO_PIN
#define LDR_ADC_GPIO_PIN	GPIO_Pin_4
#endif
#ifndef LDR_ADC_GPIO_RCC
#define LDR_ADC_GPIO_RCC	RCC_APB2Periph_GPIOA
#endif
#ifndef LDR_ADC_CHANNEL
#define LDR_ADC_CHANNEL		ADC_Channel_4
#endif

void LDR_ADC_Init(void);
uint16_t LDR_ADC_ReadRawOnce(void);
uint16_t LDR_ADC_ReadAverage(void);
uint8_t LDR_ADC_LightPercent(uint16_t raw);

/*
 * 将 12 位原始值（0～4095）映射为 **环境亮度** 百分比 0～100（反向）。
 * ADC 越大 → 百分比越小；ADC 越小 → 百分比越大（分压接法：越亮 ADC 越高时，用此函数得到“亮度%”的反向刻度，供调光等）。
 */
uint8_t LDR_ADC_InvertedPercent(uint16_t raw);

#endif
