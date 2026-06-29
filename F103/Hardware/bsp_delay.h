#ifndef BSP_DELAY_H
#define BSP_DELAY_H

#include <stdint.h>

void BSP_DelayMs(uint32_t ms);
void BSP_DelayUs(uint32_t us);

/* 用内核周期计数做微秒延时，适合 DHT11 等有严格时序的单总线 */
void BSP_DwtInit(void);
void BSP_DelayUsDwt(uint32_t us);

#endif
