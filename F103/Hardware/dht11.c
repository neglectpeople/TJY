#include "dht11.h"
#include "bsp_delay.h"
#include <string.h>
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"

static void pin_out_pp(void)
{
	GPIO_InitTypeDef g;

	g.GPIO_Pin = DHT11_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_Out_PP;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DHT11_GPIO_PORT, &g);
}

static void pin_in_pu(void)
{
	GPIO_InitTypeDef g;

	g.GPIO_Pin = DHT11_GPIO_PIN;
	g.GPIO_Mode = GPIO_Mode_IPU;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DHT11_GPIO_PORT, &g);
}

static int s_diag_stage;
static int s_diag_bit;
static uint8_t s_diag_raw[5];

void DHT11_LastDiag(int *stage, int *bit_idx, uint8_t raw[5])
{
	if (stage)
		*stage = s_diag_stage;
	if (bit_idx)
		*bit_idx = s_diag_bit;
	if (raw)
		memcpy(raw, s_diag_raw, sizeof(s_diag_raw));
}

static void diag_set(int stage, int bit_idx)
{
	s_diag_stage = stage;
	s_diag_bit = bit_idx;
}

static int wait_level(uint8_t want_high, uint32_t timeout_us)
{
	while (timeout_us--)
	{
		uint8_t hi = GPIO_ReadInputDataBit(DHT11_GPIO_PORT, DHT11_GPIO_PIN) != Bit_RESET;

		if (want_high && hi)
			return 0;
		if (!want_high && !hi)
			return 0;
		BSP_DelayUsDwt(1);
	}
	return -1;
}

void DHT11_Init(void)
{
	BSP_DwtInit();
	RCC_APB2PeriphClockCmd(DHT11_GPIO_RCC, ENABLE);
	pin_out_pp();
	GPIO_SetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN);
	memset(s_diag_raw, 0, sizeof(s_diag_raw));
	diag_set(0, -1);
}

static int dht11_read_once(float *rh_pct, float *temp_c)
{
	uint8_t raw[5];
	int i;
	uint32_t primask;

	memset(raw, 0, sizeof(raw));
	diag_set(0, -1);

	primask = __get_PRIMASK();
	__disable_irq();

	pin_out_pp();
	GPIO_SetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN);
	BSP_DelayUsDwt(5);
	GPIO_ResetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN);
	BSP_DelayUsDwt(30000);
	GPIO_SetBits(DHT11_GPIO_PORT, DHT11_GPIO_PIN);
	BSP_DelayUsDwt(35);
	pin_in_pu();
	BSP_DelayUsDwt(5);

	if (wait_level(0, 400))
	{
		diag_set(1, -1);
		goto fail;
	}
	if (wait_level(1, 400))
	{
		diag_set(2, -1);
		goto fail;
	}
	if (wait_level(0, 400))
	{
		diag_set(3, -1);
		goto fail;
	}

	for (i = 0; i < 40; i++)
	{
		uint8_t bit;

		if (wait_level(1, 250))
		{
			diag_set(4, i);
			goto fail;
		}
		BSP_DelayUsDwt(32);
		bit = (GPIO_ReadInputDataBit(DHT11_GPIO_PORT, DHT11_GPIO_PIN) != Bit_RESET)
			      ? 1U
			      : 0U;
		raw[i / 8] |= (uint8_t)(bit << (unsigned)(7 - (i % 8)));
		if (wait_level(0, 250))
		{
			diag_set(5, i);
			goto fail;
		}
	}

	__set_PRIMASK(primask);

	memcpy(s_diag_raw, raw, sizeof(raw));

	if (((raw[0] + raw[1] + raw[2] + raw[3]) & 0xFFU) != raw[4])
	{
		diag_set(6, -1);
		return -1;
	}

	*rh_pct = (float)raw[0] + (float)raw[1] * 0.1f;
	*temp_c = (float)raw[2] + (float)raw[3] * 0.1f;
	diag_set(0, -1);
	return 0;

fail:
	__set_PRIMASK(primask);
	memcpy(s_diag_raw, raw, sizeof(raw));
	return -1;
}

int DHT11_Read(float *rh_pct, float *temp_c)
{
	int a;

	if (!rh_pct || !temp_c)
		return -1;

	for (a = 0; a < 5; a++)
	{
		if (dht11_read_once(rh_pct, temp_c) == 0)
			return 0;
		BSP_DelayMs(20);
	}
	return -1;
}
