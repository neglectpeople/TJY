#include "tb6612_fan.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_tim.h"

#define TB6612_PWM_TICK_HZ       1000000U
#define TB6612_PWM_PERIOD_TICKS (TB6612_PWM_TICK_HZ / TB6612_PWM_HZ)

static uint32_t tim2_apb1_timer_hz(void)
{
	RCC_ClocksTypeDef rcc;

	RCC_GetClocksFreq(&rcc);
	if (rcc.HCLK_Frequency == rcc.PCLK1_Frequency)
		return rcc.PCLK1_Frequency;
	return rcc.PCLK1_Frequency * 2U;
}

static void dir_pins_coast(void)
{
	GPIO_WriteBit(TB6612_AIN1_PORT, TB6612_AIN1_PIN, Bit_RESET);
	GPIO_WriteBit(TB6612_AIN2_PORT, TB6612_AIN2_PIN, Bit_RESET);
}

static void dir_pins_forward(void)
{
	GPIO_WriteBit(TB6612_AIN1_PORT, TB6612_AIN1_PIN, Bit_SET);
	GPIO_WriteBit(TB6612_AIN2_PORT, TB6612_AIN2_PIN, Bit_RESET);
}

void TB6612_Fan_Init(void)
{
	GPIO_InitTypeDef g;
	TIM_TimeBaseInitTypeDef tb;
	TIM_OCInitTypeDef oc;
	uint32_t timclk;
	uint16_t psc;

	RCC_APB1PeriphClockCmd(TB6612_TIM_RCC, ENABLE);
	RCC_APB2PeriphClockCmd(
		TB6612_PWM_GPIO_RCC | TB6612_DIR_GPIO_RCC | RCC_APB2Periph_AFIO, ENABLE);

	g.GPIO_Pin = TB6612_PWM_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_AF_PP;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(TB6612_PWM_GPIO_PORT, &g);

	g.GPIO_Pin = TB6612_AIN1_PIN | TB6612_AIN2_PIN;
	g.GPIO_Mode = GPIO_Mode_Out_PP;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(TB6612_AIN1_PORT, &g);
	if (TB6612_AIN2_PORT != TB6612_AIN1_PORT)
		GPIO_Init(TB6612_AIN2_PORT, &g);

	dir_pins_coast();

	timclk = tim2_apb1_timer_hz();
	{
		uint32_t div = timclk / TB6612_PWM_TICK_HZ;
		if (div == 0U)
			div = 1U;
		psc = (uint16_t)(div - 1U);
	}

	TIM_DeInit(TB6612_TIM);
	tb.TIM_Prescaler = psc;
	tb.TIM_CounterMode = TIM_CounterMode_Up;
	tb.TIM_Period = (uint16_t)(TB6612_PWM_PERIOD_TICKS - 1U);
	tb.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInit(TB6612_TIM, &tb);

	oc.TIM_OCMode = TIM_OCMode_PWM1;
	oc.TIM_OutputState = TIM_OutputState_Enable;
	oc.TIM_OutputNState = TIM_OutputNState_Disable;
	oc.TIM_Pulse = 0U;
	oc.TIM_OCPolarity = TIM_OCPolarity_High;
	oc.TIM_OCNPolarity = TIM_OCNPolarity_High;
	oc.TIM_OCIdleState = TIM_OCIdleState_Reset;
	oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
	TIM_OC1Init(TB6612_TIM, &oc);
	TIM_OC1PreloadConfig(TB6612_TIM, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(TB6612_TIM, ENABLE);
	TIM_Cmd(TB6612_TIM, ENABLE);
}

void TB6612_Fan_SetSpeedPercent(uint8_t percent)
{
	uint32_t pulse;

	if (percent > 100U)
		percent = 100U;

	if (percent == 0U)
	{
		dir_pins_coast();
		TIM_SetCompare1(TB6612_TIM, 0U);
		return;
	}

	dir_pins_forward();
	pulse = ((uint32_t)percent * (TB6612_PWM_PERIOD_TICKS - 1U) + 50U) / 100U;
	TIM_SetCompare1(TB6612_TIM, (uint16_t)pulse);
}
