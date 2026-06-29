#include "bsp_delay.h"
#include "stm32f10x.h"

#define DEM_CR		(*(volatile uint32_t *)0xE000EDFCU)
#define DEM_CR_TRCENA	(1UL << 24)
#define DWT_CTRL	(*(volatile uint32_t *)0xE0001000U)
#define DWT_CYCCNT	(*(volatile uint32_t *)0xE0001004U)
#define DWT_CYCCNTENA	(1UL << 0)

void BSP_DwtInit(void)
{
	DEM_CR |= DEM_CR_TRCENA;
	DWT_CYCCNT = 0U;
	DWT_CTRL |= DWT_CYCCNTENA;
}

void BSP_DelayUsDwt(uint32_t us)
{
	uint32_t ticks;
	uint32_t start;

	if (SystemCoreClock < 1000000UL)
	{
		BSP_DelayUs(us);
		return;
	}
	ticks = us * (SystemCoreClock / 1000000UL);
	if (ticks == 0U)
		ticks = 1U;
	start = DWT_CYCCNT;
	while ((DWT_CYCCNT - start) < ticks)
		;
}

void BSP_DelayUs(uint32_t us)
{
	uint32_t cycles = (SystemCoreClock / 1000000U) * us / 4U;
	if (cycles == 0U)
		cycles = 1U;
	while (cycles--)
	{
		__NOP();
	}
}

void BSP_DelayMs(uint32_t ms)
{
	while (ms--)
		BSP_DelayUs(1000U);
}
