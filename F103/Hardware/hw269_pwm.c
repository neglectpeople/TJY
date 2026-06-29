#include "hw269_pwm.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_tim.h"

#define HW269_PWM_TICK_HZ       1000000U
#define HW269_PWM_PERIOD_TICKS  (HW269_PWM_TICK_HZ / HW269_PWM_HZ)

static uint32_t tim1_apb2_timer_hz(void)
{
    RCC_ClocksTypeDef rcc;

    RCC_GetClocksFreq(&rcc);
    if (rcc.HCLK_Frequency == rcc.PCLK2_Frequency)
        return rcc.PCLK2_Frequency;
    return rcc.PCLK2_Frequency * 2U;
}

void HW269_Init(void)
{
    GPIO_InitTypeDef g;
    TIM_TimeBaseInitTypeDef tb;
    TIM_OCInitTypeDef oc;
    uint32_t timclk;
    uint16_t psc;

    RCC_APB2PeriphClockCmd(HW269_TIM_RCC | HW269_GPIO_RCC | RCC_APB2Periph_AFIO, ENABLE);

    g.GPIO_Pin = HW269_GPIO_PIN;
    g.GPIO_Mode = GPIO_Mode_AF_PP;
    g.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(HW269_GPIO_PORT, &g);

    timclk = tim1_apb2_timer_hz();
    {
        uint32_t div = timclk / HW269_PWM_TICK_HZ;
        if (div == 0U)
            div = 1U;
        psc = (uint16_t)(div - 1U);
    }

    TIM_DeInit(HW269_TIM);
    tb.TIM_Prescaler = psc;
    tb.TIM_CounterMode = TIM_CounterMode_Up;
    tb.TIM_Period = (uint16_t)(HW269_PWM_PERIOD_TICKS - 1U);
    tb.TIM_ClockDivision = TIM_CKD_DIV1;
    tb.TIM_RepetitionCounter = 0U;
    TIM_TimeBaseInit(HW269_TIM, &tb);

    oc.TIM_OCMode = TIM_OCMode_PWM1;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_OutputNState = TIM_OutputNState_Disable;
    oc.TIM_Pulse = 0U;
    oc.TIM_OCPolarity = TIM_OCPolarity_High;
    oc.TIM_OCNPolarity = TIM_OCNPolarity_High;
    oc.TIM_OCIdleState = TIM_OCIdleState_Reset;
    oc.TIM_OCNIdleState = TIM_OCIdleState_Reset;
    TIM_OC1Init(HW269_TIM, &oc);
    TIM_OC1PreloadConfig(HW269_TIM, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(HW269_TIM, ENABLE);
    TIM_CtrlPWMOutputs(HW269_TIM, ENABLE);
    TIM_Cmd(HW269_TIM, ENABLE);
}

void HW269_SetBrightnessPercent(uint8_t percent)
{
    uint32_t pulse;

    if (percent > 100U)
        percent = 100U;

    pulse = ((uint32_t)percent * (HW269_PWM_PERIOD_TICKS - 1U) + 50U) / 100U;
    TIM_SetCompare1(HW269_TIM, (uint16_t)pulse);
}
