#ifndef IR_THROUGH_H
#define IR_THROUGH_H

/*
 * 对射式红外：接收端 OUT -> MCU（默认 PA1），与发射端成对使用。
 *
 * IR_Through_Read()：1 = 光路通（无遮挡），0 = 光被挡。
 *
 * IR_THROUGH_CLEAR_IS_HIGH：光路通（未挡）时 OUT 的电平。
 *   =1（常见）：未挡为高、挡光拉低。
 *   =0：未挡为低、挡光为高（与实测相反时在 Keil Define 里写 0）。
 *
 * IR_THROUGH_INPUT_PULLUP：1=内部上拉；0=浮空（接收板已带上拉时用 0）。
 */
#ifndef IR_THROUGH_GPIO_PORT
#define IR_THROUGH_GPIO_PORT	GPIOA
#endif
#ifndef IR_THROUGH_GPIO_PIN
#define IR_THROUGH_GPIO_PIN	GPIO_Pin_1
#endif
#ifndef IR_THROUGH_GPIO_RCC
#define IR_THROUGH_GPIO_RCC	RCC_APB2Periph_GPIOA
#endif
#ifndef IR_THROUGH_CLEAR_IS_HIGH
/* 你的对射板实测：未挡 -> OUT 低；挡光 -> OUT 高。
 * 所以这里设为 0；若以后换了一块「未挡为高」的板子，把这里改回 1 即可。 */
#define IR_THROUGH_CLEAR_IS_HIGH	0
#endif
#ifndef IR_THROUGH_INPUT_PULLUP
#define IR_THROUGH_INPUT_PULLUP		0
#endif

void IR_Through_Init(void);
int IR_Through_Read(void);
int IR_Through_PinIsHigh(void);

#endif
