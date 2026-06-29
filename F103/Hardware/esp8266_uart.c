#include "esp8266_uart.h"
#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_usart.h"
#include "misc.h"
#include "FreeRTOS.h"
#include "task.h"

#if ESP_MIRROR_USART1_TO_USART3
#include "usart3_dbg.h"
#endif

/*
 * USART1 RX：中断里收字节 + 软件环形缓冲（ESP_RX_RB_SIZE 字节）。
 * 不能再只靠主循环轮询：否则 PC 在约 0.35ms 内发完 OK\r\n 共 4 字节时，
 * 主循环里 vTaskDelay(1) 尚未读 DR，后续字节会触发 ORE 被硬件覆盖丢失。
 */
#define ESP_RX_RB_SIZE 1024U
static volatile uint8_t s_rx_rb[ESP_RX_RB_SIZE];
static volatile uint16_t s_rx_head; /* ISR 写入位置（head） */
static volatile uint16_t s_rx_tail; /* 任务读取位置（tail） */
static volatile uint32_t s_rx_dropped; /* 缓冲满或溢出丢弃计数 */
static TaskHandle_t s_rx_notify_task;

static void esp8266_uart_push_rx_byte(uint8_t b, BaseType_t *xHigherPriorityTaskWoken)
{
	uint16_t next = (uint16_t)((s_rx_head + 1U) % ESP_RX_RB_SIZE);

	if (next == s_rx_tail)
	{
		s_rx_dropped++;
		return;
	}

	s_rx_rb[s_rx_head] = b;
	s_rx_head = next;
	if (s_rx_notify_task != NULL)
		vTaskNotifyGiveFromISR(s_rx_notify_task, xHigherPriorityTaskWoken);
}

static void esp8266_uart_gpio_init(void)
{
	GPIO_InitTypeDef g;
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

	g.GPIO_Pin = GPIO_Pin_9;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	g.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOA, &g);

	g.GPIO_Pin = GPIO_Pin_10;
	g.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &g);
}

static void esp8266_uart_nvic_init(void)
{
	NVIC_InitTypeDef n;

	n.NVIC_IRQChannel = USART1_IRQn;
	/* We now use vTaskNotifyGiveFromISR() to wake EmqxTask immediately when RX
	 * bytes arrive, so USART1 IRQ priority must be numerically >= the
	 * FreeRTOS max-syscall priority (11 in this project). */
	n.NVIC_IRQChannelPreemptionPriority = 12;
	n.NVIC_IRQChannelSubPriority = 0;
	n.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&n);
}

void USART1_IRQHandler(void);
void USART1_IRQHandler(void)
{
	uint16_t sr = USART1->SR;
	BaseType_t xHigherPriorityTaskWoken = pdFALSE;

	/* ORE/NE/FE/PE：必须先读 SR，再读 DR 才能清除标志 */
	if (sr & (USART_FLAG_ORE | USART_FLAG_NE | USART_FLAG_FE | USART_FLAG_PE))
	{
		uint8_t b = (uint8_t)(USART1->DR & 0xFFU);
		if (sr & USART_FLAG_RXNE)
			esp8266_uart_push_rx_byte(b, &xHigherPriorityTaskWoken);
		else
			s_rx_dropped++;
		portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
		return;
	}
	if (sr & USART_FLAG_RXNE)
	{
		uint8_t b = (uint8_t)(USART1->DR & 0xFFU);
		esp8266_uart_push_rx_byte(b, &xHigherPriorityTaskWoken);
	}
	portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

uint32_t Esp8266_RxDropped(void)
{
	return s_rx_dropped;
}

void Esp8266_SetRxNotifyTask(TaskHandle_t task)
{
	s_rx_notify_task = task;
}

void Esp8266_UartInit(void)
{
	Esp8266_UartInitBaud(115200);
}

void Esp8266_UartInitBaud(uint32_t baud)
{
	USART_InitTypeDef u;
	volatile uint32_t junk;

	esp8266_uart_gpio_init();

	USART_StructInit(&u);
	u.USART_BaudRate = baud;
	u.USART_WordLength = USART_WordLength_8b;
	u.USART_StopBits = USART_StopBits_1;
	u.USART_Parity = USART_Parity_No;
	u.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	u.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART1, &u);
	USART_Cmd(USART1, ENABLE);

	/* 清残留错误：ORE/RXNE/NE/FE/PE 需按手册先读 SR 再读 DR 才清除 */
	junk = USART1->SR;
	junk = USART1->DR;
	(void)junk;

	/* 复位 ring buffer，再打开 RXNE 中断 */
	s_rx_head = 0;
	s_rx_tail = 0;
	s_rx_dropped = 0;
	esp8266_uart_nvic_init();
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
}

void Esp8266_SendByte(uint8_t b)
{
	TickType_t stall = xTaskGetTickCount();

	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
	{
		if ((xTaskGetTickCount() - stall) > pdMS_TO_TICKS(500))
		{
#if ESP_MIRROR_USART1_TO_USART3
			USART3_SendStr("[U1-ERR] USART1 TXE timeout (clock/periph?)\r\n");
#endif
			return;
		}
		taskYIELD();
	}
	USART_SendData(USART1, b);
}

void Esp8266_SendBytes(const uint8_t *p, size_t n)
{
	size_t i;

	if (!p)
		return;
	for (i = 0; i < n; i++)
		Esp8266_SendByte(p[i]);
}

void Esp8266_SendStr(const char *s)
{
#if ESP_MIRROR_USART1_TO_USART3
	const char *p = s;
#endif
	if (!s)
		return;
#if ESP_MIRROR_USART1_TO_USART3
	USART3_SendStr("[U1-TX] ");
	USART3_SendStr(p);
#endif
	while (*s)
		Esp8266_SendByte((uint8_t)*s++);
}

void Esp8266_DebugTxPatternOnPa9(void)
{
	unsigned i;

	for (i = 0U; i < 24U; i++)
	{
		Esp8266_SendByte(0x55U);
		vTaskDelay(pdMS_TO_TICKS(2));
	}
}

void Esp8266_UartDrainMs(uint32_t ms)
{
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(ms);

	/* tail=head 丢弃软件环形缓冲；硬件 DR 仍由 ISR 读空 */
	s_rx_tail = s_rx_head;

	while (xTaskGetTickCount() < end)
	{
		s_rx_tail = s_rx_head;
		vTaskDelay(1);
	}
}

int Esp8266_RecvByte(uint8_t *c, uint32_t timeout_ms)
{
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

	if (!c)
		return 0;
	for (;;)
	{
		if (s_rx_tail != s_rx_head)
		{
			*c = s_rx_rb[s_rx_tail];
			s_rx_tail = (uint16_t)((s_rx_tail + 1U) % ESP_RX_RB_SIZE);
			return 1;
		}
		if (xTaskGetTickCount() >= end)
			return 0;
		vTaskDelay(1);
	}
}

int Esp8266_RecvLine(char *buf, size_t cap, uint32_t timeout_ms)
{
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);
	size_t i = 0;

	if (!buf || cap < 2U)
		return 0;
	while (xTaskGetTickCount() < end)
	{
		uint8_t ch;

		if (!Esp8266_RecvByte(&ch, 5U))
			continue;
		if (ch == '\r')
			continue;
		if (ch == '\n')
		{
			buf[i] = '\0';
			return 1;
		}
		if (i + 1U < cap)
			buf[i++] = (char)ch;
		else
		{
			buf[i] = '\0';
			return 1;
		}
	}
	buf[0] = '\0';
	return 0;
}
