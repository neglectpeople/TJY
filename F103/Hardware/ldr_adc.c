#include "ldr_adc.h"
#include "stm32f10x.h"
#include "stm32f10x_adc.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"

void LDR_ADC_Init(void)
{
	GPIO_InitTypeDef g;
	ADC_InitTypeDef a;

	RCC_APB2PeriphClockCmd(LDR_ADC_GPIO_RCC | RCC_APB2Periph_ADC1, ENABLE);
	RCC_ADCCLKConfig(RCC_PCLK2_Div6);

	g.GPIO_Pin = LDR_ADC_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_AIN;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(LDR_ADC_GPIO_PORT, &g);

	ADC_DeInit(ADC1);
	a.ADC_Mode = ADC_Mode_Independent;
	a.ADC_ScanConvMode = DISABLE;
	a.ADC_ContinuousConvMode = DISABLE;
	a.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
	a.ADC_DataAlign = ADC_DataAlign_Right;
	a.ADC_NbrOfChannel = 1;
	ADC_Init(ADC1, &a);

	ADC_RegularChannelConfig(ADC1, LDR_ADC_CHANNEL, 1, ADC_SampleTime_55Cycles5);
	ADC_Cmd(ADC1, ENABLE);

	ADC_ResetCalibration(ADC1);
	while (ADC_GetResetCalibrationStatus(ADC1))
		;
	ADC_StartCalibration(ADC1);
	while (ADC_GetCalibrationStatus(ADC1))
		;
}

uint16_t LDR_ADC_ReadRawOnce(void)
{
	ADC_SoftwareStartConvCmd(ADC1, ENABLE);
	while (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC))
		;
	return (uint16_t)ADC_GetConversionValue(ADC1);
}

uint16_t LDR_ADC_ReadAverage(void)
{
	uint32_t sum = 0U;
	unsigned i;

	for (i = 0U; i < 8U; i++)
		sum += (uint32_t)LDR_ADC_ReadRawOnce();
	return (uint16_t)((sum + 4U) / 8U);
}

#define LDR_ADC_FULLSCALE	4095U

uint8_t LDR_ADC_LightPercent(uint16_t raw)
{
	uint32_t fwd;

	if (raw >= LDR_ADC_FULLSCALE)
		return 100U;

	fwd = ((uint32_t)raw * 100U + (LDR_ADC_FULLSCALE / 2U)) / LDR_ADC_FULLSCALE;
	if (fwd > 100U)
		fwd = 100U;
	return (uint8_t)fwd;
}

uint8_t LDR_ADC_InvertedPercent(uint16_t raw)
{
	uint32_t fwd;

	if (raw >= LDR_ADC_FULLSCALE)
		return 0U;

	/* 与 LDR_ADC_LightPercent 对称：fwd 仍为 raw/4095*100（四舍五入），返回值取 100-fwd */
	fwd = ((uint32_t)raw * 100U + (LDR_ADC_FULLSCALE / 2U)) / LDR_ADC_FULLSCALE;
	if (fwd > 100U)
		fwd = 100U;
	return (uint8_t)(100U - fwd);
}
