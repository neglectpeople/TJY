#include "tts_lu6288.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_usart.h"
#include <string.h>

#define TTS_TEXT_MAX	200U

static volatile unsigned s_speak_count;

/*
 * 用忙等发串口：故意不用 taskYIELD()/FreeRTOS API。
 * 本函数可能在 vTaskStartScheduler() 之前被调用（开机播报），
 * 此时调度器尚未运行，调用 taskYIELD 会触发 PendSV 使用未初始化的 PSP 而卡死。
 * 9600bps 下单帧很短（< 30ms 量级），忙等可接受。
 */
static void tts_uart_send_byte(uint8_t b)
{
	volatile uint32_t timeout = 0U;

	while (USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET)
	{
		if (++timeout > 2000000UL)
			return;
	}
	USART_SendData(USART3, b);
}

void Tts_Init(void)
{
	GPIO_InitTypeDef g;
	USART_InitTypeDef u;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

	g.GPIO_Pin = GPIO_Pin_10;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	g.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOB, &g);

	g.GPIO_Pin = GPIO_Pin_11;
	g.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOB, &g);

	USART_StructInit(&u);
	u.USART_BaudRate = TTS_BAUD;
	u.USART_WordLength = USART_WordLength_8b;
	u.USART_StopBits = USART_StopBits_1;
	u.USART_Parity = USART_Parity_No;
	u.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	u.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART3, &u);
	USART_Cmd(USART3, ENABLE);

#if TTS_USE_BUSY_PIN
	/* BUSY：勿与 TB6612 AIN2（默认 PB12）共用；此处引脚可按硬件修改 */
	g.GPIO_Pin = GPIO_Pin_12;
	g.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOB, &g);
#endif
}

#if TTS_USE_BUSY_PIN
/* BUSY 高表示模块正在播报，等到变低再继续 */
static void tts_wait_busy_idle(void)
{
	volatile uint32_t guard = 0U;

	while (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_12) == Bit_SET)
	{
		if (++guard > 8000000UL)
			break;
	}
}
#endif

int Tts_Speak(const char *gb2312_text)
{
	size_t tlen;

	if (!gb2312_text)
		return -1;
	tlen = strlen(gb2312_text);
	if (tlen == 0U || tlen > TTS_TEXT_MAX)
		return -1;
	return Tts_SpeakBytes((const uint8_t *)gb2312_text, (unsigned)tlen);
}

int Tts_SpeakBytes(const uint8_t *bytes, unsigned len)
{
	unsigned i;

	if (!bytes || len == 0U || len > TTS_TEXT_MAX)
		return -1;

	/* LU6288 文本帧："<G>" + GB2312 字节序列 + "\r\n"
	 * （与串口助手勾选「发送新行」一致，已实测可用） */
	tts_uart_send_byte((uint8_t)'<');
	tts_uart_send_byte((uint8_t)'G');
	tts_uart_send_byte((uint8_t)'>');
	for (i = 0; i < len; i++)
		tts_uart_send_byte(bytes[i]);
	tts_uart_send_byte((uint8_t)'\r');
	tts_uart_send_byte((uint8_t)'\n');

	s_speak_count++;

#if TTS_USE_BUSY_PIN
	{
		volatile uint32_t startup;
		for (startup = 0; startup < 200000UL; startup++)
			;
		tts_wait_busy_idle();
	}
#endif
	return 0;
}

unsigned Tts_DbgSpeakCount(void)
{
	return s_speak_count;
}
