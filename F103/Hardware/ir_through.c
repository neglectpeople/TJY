#include "ir_through.h"
#include "bsp_delay.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"

void IR_Through_Init(void)
{
	GPIO_InitTypeDef g;

	RCC_APB2PeriphClockCmd(IR_THROUGH_GPIO_RCC, ENABLE);
	g.GPIO_Pin = IR_THROUGH_GPIO_PIN;
#if IR_THROUGH_INPUT_PULLUP
	g.GPIO_Mode = GPIO_Mode_IPU;
#else
	g.GPIO_Mode = GPIO_Mode_IN_FLOATING;
#endif
	g.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(IR_THROUGH_GPIO_PORT, &g);
}

int IR_Through_PinIsHigh(void)
{
	int nhi = 0;
	unsigned i;

	for (i = 0; i < 5U; i++)
	{
		if (GPIO_ReadInputDataBit(IR_THROUGH_GPIO_PORT, IR_THROUGH_GPIO_PIN) != Bit_RESET)
			nhi++;
		BSP_DelayUs(30);
	}
	return (nhi >= 3) ? 1 : 0;
}

int IR_Through_Read(void)
{
	int pin_high = IR_Through_PinIsHigh();

#if IR_THROUGH_CLEAR_IS_HIGH
	return pin_high ? 1 : 0;
#else
	return pin_high ? 0 : 1;
#endif
}
