#include "hcsr04.h"
#include "bsp_delay.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "FreeRTOS.h"
#include "task.h"

#define DWT_CYCCNT	(*(volatile uint32_t *)0xE0001004U)

#define WAIT_RISE_US	3000U
#define WAIT_FALL_US	30000U

static uint32_t cycles_to_us(uint32_t cyc)
{
	uint32_t mhz = SystemCoreClock / 1000000U;

	if (mhz == 0U)
		mhz = 1U;
	return cyc / mhz;
}

static int echo_wait_high(uint32_t timeout_us)
{
	uint32_t t0;

	t0 = DWT_CYCCNT;
	while (GPIO_ReadInputDataBit(HCSR04_ECHO_GPIO_PORT, HCSR04_ECHO_GPIO_PIN) == Bit_RESET)
	{
		if (cycles_to_us(DWT_CYCCNT - t0) > timeout_us)
			return -1;
	}
	return 0;
}

static int echo_wait_low(uint32_t timeout_us)
{
	uint32_t t0;

	t0 = DWT_CYCCNT;
	while (GPIO_ReadInputDataBit(HCSR04_ECHO_GPIO_PORT, HCSR04_ECHO_GPIO_PIN) != Bit_RESET)
	{
		if (cycles_to_us(DWT_CYCCNT - t0) > timeout_us)
			return -1;
	}
	return 0;
}

void Hcsr04_Init(void)
{
	GPIO_InitTypeDef g;

	BSP_DwtInit();
	RCC_APB2PeriphClockCmd(HCSR04_TRIG_GPIO_RCC | HCSR04_ECHO_GPIO_RCC, ENABLE);

	g.GPIO_Pin = HCSR04_TRIG_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_Out_PP;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(HCSR04_TRIG_GPIO_PORT, &g);
	GPIO_ResetBits(HCSR04_TRIG_GPIO_PORT, HCSR04_TRIG_GPIO_PIN);

	g.GPIO_Pin = HCSR04_ECHO_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(HCSR04_ECHO_GPIO_PORT, &g);
}

int Hcsr04_ReadCm(uint16_t *out_cm)
{
	uint32_t t_rise;
	uint32_t width_cyc;
	uint32_t us;
	uint32_t cm;

	if (!out_cm)
		return -1;

	vTaskSuspendAll();

	GPIO_ResetBits(HCSR04_TRIG_GPIO_PORT, HCSR04_TRIG_GPIO_PIN);
	BSP_DelayUsDwt(5U);
	GPIO_SetBits(HCSR04_TRIG_GPIO_PORT, HCSR04_TRIG_GPIO_PIN);
	BSP_DelayUsDwt(12U);
	GPIO_ResetBits(HCSR04_TRIG_GPIO_PORT, HCSR04_TRIG_GPIO_PIN);

	if (echo_wait_high(WAIT_RISE_US) != 0)
	{
		(void)xTaskResumeAll();
		return -1;
	}

	t_rise = DWT_CYCCNT;
	if (echo_wait_low(WAIT_FALL_US) != 0)
	{
		(void)xTaskResumeAll();
		return -1;
	}

	width_cyc = DWT_CYCCNT - t_rise;
	(void)xTaskResumeAll();

	us = cycles_to_us(width_cyc);
	/* cm = us / 58£¨Àƒ…·ŒÂ»Î */
	cm = (us + 29U) / 58U;
	if (cm < 2U)
		cm = 0U;
	if (cm > 400U)
		cm = 400U;
	if (cm == 0U)
		return -1;

	*out_cm = (uint16_t)cm;
	return 0;
}
