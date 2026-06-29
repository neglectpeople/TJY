#include "sg90_pwm.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_tim.h"

#define PWM_PERIOD_TICKS	20000U
#define PULSE_US_MIN		500U
#define PULSE_US_MAX		2500U
#define PULSE_US_DEFAULT	1500U

static uint32_t tim_apb1_timer_hz(void)
{
	RCC_ClocksTypeDef rcc;

	RCC_GetClocksFreq(&rcc);
	if (rcc.HCLK_Frequency == rcc.PCLK1_Frequency)
		return rcc.PCLK1_Frequency;
	return rcc.PCLK1_Frequency * 2U;
}

void SG90_Init(void)
{
	GPIO_InitTypeDef g;
	TIM_TimeBaseInitTypeDef tb;
	TIM_OCInitTypeDef oc;
	uint32_t timclk;
	uint16_t psc;

	RCC_APB1PeriphClockCmd(SG90_TIM_RCC, ENABLE);
	RCC_APB2PeriphClockCmd(SG90_GPIO_RCC | RCC_APB2Periph_AFIO, ENABLE);

	g.GPIO_Pin = SG90_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_AF_PP;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(SG90_GPIO_PORT, &g);

	timclk = tim_apb1_timer_hz();
	{
		uint32_t div;

		div = timclk / 1000000U;
		if (div == 0U)
			div = 1U;
		psc = (uint16_t)(div - 1U);
	}

	TIM_DeInit(SG90_TIM);
	tb.TIM_Prescaler = psc;
	tb.TIM_CounterMode = TIM_CounterMode_Up;
	tb.TIM_Period = (uint16_t)(PWM_PERIOD_TICKS - 1U);
	tb.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInit(SG90_TIM, &tb);

	oc.TIM_OCMode = TIM_OCMode_PWM1;
	oc.TIM_OutputState = TIM_OutputState_Enable;
	oc.TIM_OutputNState = TIM_OutputNState_Disable;
	oc.TIM_Pulse = PULSE_US_DEFAULT;
	oc.TIM_OCPolarity = TIM_OCPolarity_High;
	oc.TIM_OCNPolarity = TIM_OCNPolarity_High;
	oc.TIM_OCIdleState = TIM_OCIdleState_Reset;
	oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
	TIM_OC1Init(SG90_TIM, &oc);
	TIM_OC1PreloadConfig(SG90_TIM, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(SG90_TIM, ENABLE);
	TIM_Cmd(SG90_TIM, ENABLE);
}

void SG90_SetPulseUs(unsigned pulse_us)
{
	if (pulse_us < PULSE_US_MIN)
		pulse_us = PULSE_US_MIN;
	if (pulse_us > PULSE_US_MAX)
		pulse_us = PULSE_US_MAX;
	if (pulse_us >= PWM_PERIOD_TICKS)
		pulse_us = PWM_PERIOD_TICKS - 1U;
	TIM_SetCompare1(SG90_TIM, (uint16_t)pulse_us);
}

void SG90_SetAngleDegrees(int degrees)
{
	unsigned pulse;

	if (degrees < 0)
		degrees = 0;
	if (degrees > 180)
		degrees = 180;

	pulse = 1000U + (unsigned)((degrees * 1000 + 90) / 180);
	SG90_SetPulseUs(pulse);
}
