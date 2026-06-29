#include "i2c_hw.h"
#include "stm32f10x.h"
#include "stm32f10x_i2c.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_gpio.h"

#define I2Cx			I2C1
#define I2C_GPIO		GPIOB
#define I2C_RCC_APB1	RCC_APB1Periph_I2C1
#define I2C_RCC_APB2	RCC_APB2Periph_GPIOB

#if I2C1_USE_REMAP
#define I2C_SCL_PIN		GPIO_Pin_8
#define I2C_SDA_PIN		GPIO_Pin_9
#else
#define I2C_SCL_PIN		GPIO_Pin_6
#define I2C_SDA_PIN		GPIO_Pin_7
#endif

#define TIMEOUT_LOOP	400000U

static void i2c_clear_af(void)
{
	volatile uint32_t sr;

	if (I2C_GetFlagStatus(I2Cx, I2C_FLAG_AF) != RESET)
	{
		sr = I2Cx->SR1;
		(void)I2Cx->SR2;
		(void)sr;
		I2C_ClearFlag(I2Cx, I2C_FLAG_AF);
	}
}

static int wait_flag(uint32_t flag, FlagStatus status)
{
	uint32_t n = TIMEOUT_LOOP;
	while (I2C_GetFlagStatus(I2Cx, flag) != status)
	{
		if (--n == 0U)
			return -1;
	}
	return 0;
}

static void i2c_bus_recover_bitbang(void)
{
	GPIO_InitTypeDef gpio;
	uint32_t n;

	I2C_Cmd(I2Cx, DISABLE);
	gpio.GPIO_Pin = I2C_SCL_PIN | I2C_SDA_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_OD;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(I2C_GPIO, &gpio);
	GPIO_SetBits(I2C_GPIO, I2C_SDA_PIN);
	for (n = 0; n < 16U; n++)
	{
		GPIO_ResetBits(I2C_GPIO, I2C_SCL_PIN);
		for (volatile uint32_t d = 0; d < 400U; d++)
			;
		GPIO_SetBits(I2C_GPIO, I2C_SCL_PIN);
		for (volatile uint32_t d = 0; d < 400U; d++)
			;
	}
	GPIO_SetBits(I2C_GPIO, I2C_SCL_PIN | I2C_SDA_PIN);
}

void I2C_HW_Init(void)
{
	RCC_APB2PeriphClockCmd(I2C_RCC_APB2 | RCC_APB2Periph_AFIO, ENABLE);
	RCC_APB1PeriphClockCmd(I2C_RCC_APB1, ENABLE);

#if I2C1_USE_REMAP
	GPIO_PinRemapConfig(GPIO_Remap_I2C1, ENABLE);
#endif

	i2c_bus_recover_bitbang();

	GPIO_InitTypeDef gpio;
	gpio.GPIO_Pin = I2C_SCL_PIN | I2C_SDA_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AF_OD;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(I2C_GPIO, &gpio);

	I2C_DeInit(I2Cx);
	I2C_InitTypeDef i2c;
	i2c.I2C_Mode = I2C_Mode_I2C;
	i2c.I2C_DutyCycle = I2C_DutyCycle_2;
	i2c.I2C_OwnAddress1 = 0x00;
	i2c.I2C_Ack = I2C_Ack_Enable;
	i2c.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
	i2c.I2C_ClockSpeed = 100000;
	I2C_Init(I2Cx, &i2c);
	I2C_Cmd(I2Cx, ENABLE);
}

static void bus_reset(void)
{
	I2C_GenerateSTOP(I2Cx, ENABLE);
	i2c_clear_af();
	I2C_SoftwareResetCmd(I2Cx, ENABLE);
	I2C_SoftwareResetCmd(I2Cx, DISABLE);
	I2C_Cmd(I2Cx, ENABLE);
}

int I2C_HW_IsAddrAck(uint8_t addr7)
{
	if (wait_flag(I2C_FLAG_BUSY, RESET) != 0)
	{
		bus_reset();
		return -1;
	}

	I2C_GenerateSTART(I2Cx, ENABLE);
	if (wait_flag(I2C_FLAG_SB, SET) != 0)
		goto fail;

	I2C_Send7bitAddress(I2Cx, addr7, I2C_Direction_Transmitter);
	if (wait_flag(I2C_FLAG_ADDR, SET) != 0)
		goto nak;

	(void)I2Cx->SR2;
	I2C_GenerateSTOP(I2Cx, ENABLE);
	return 0;

nak:
	I2C_GenerateSTOP(I2Cx, ENABLE);
	i2c_clear_af();
	bus_reset();
	return -1;

fail:
	I2C_GenerateSTOP(I2Cx, ENABLE);
	i2c_clear_af();
	bus_reset();
	return -1;
}

int I2C_HW_Write(uint8_t addr7, const uint8_t *data, uint16_t len)
{
	if (len == 0U)
		return 0;

	I2C_AcknowledgeConfig(I2Cx, ENABLE);

	if (wait_flag(I2C_FLAG_BUSY, RESET) != 0)
	{
		bus_reset();
		return -1;
	}

	I2C_GenerateSTART(I2Cx, ENABLE);
	if (wait_flag(I2C_FLAG_SB, SET) != 0)
		goto fail;

	I2C_Send7bitAddress(I2Cx, addr7, I2C_Direction_Transmitter);
	if (wait_flag(I2C_FLAG_ADDR, SET) != 0)
		goto fail;
	(void)I2Cx->SR2;

	for (uint16_t i = 0; i < len; i++)
	{
		if (wait_flag(I2C_FLAG_TXE, SET) != 0)
			goto fail;
		I2C_SendData(I2Cx, data[i]);
	}
	if (wait_flag(I2C_FLAG_BTF, SET) != 0)
		goto fail;

	I2C_GenerateSTOP(I2Cx, ENABLE);
	return 0;

fail:
	I2C_GenerateSTOP(I2Cx, ENABLE);
	i2c_clear_af();
	bus_reset();
	return -1;
}

int I2C_HW_WriteRead(uint8_t addr7,
		     const uint8_t *tx, uint16_t txLen,
		     uint8_t *rx, uint16_t rxLen)
{
	I2C_AcknowledgeConfig(I2Cx, ENABLE);

	if (wait_flag(I2C_FLAG_BUSY, RESET) != 0)
	{
		bus_reset();
		return -1;
	}

	if (txLen > 0U)
	{
		I2C_GenerateSTART(I2Cx, ENABLE);
		if (wait_flag(I2C_FLAG_SB, SET) != 0)
			goto fail;

		I2C_Send7bitAddress(I2Cx, addr7, I2C_Direction_Transmitter);
		if (wait_flag(I2C_FLAG_ADDR, SET) != 0)
			goto fail;
		(void)I2Cx->SR2;

		for (uint16_t i = 0; i < txLen; i++)
		{
			if (wait_flag(I2C_FLAG_TXE, SET) != 0)
				goto fail;
			I2C_SendData(I2Cx, tx[i]);
		}
		if (wait_flag(I2C_FLAG_BTF, SET) != 0)
			goto fail;

		if (rxLen == 0U)
		{
			I2C_GenerateSTOP(I2Cx, ENABLE);
			return 0;
		}

		I2C_GenerateSTART(I2Cx, ENABLE);
		if (wait_flag(I2C_FLAG_SB, SET) != 0)
			goto fail;
	}
	else if (rxLen == 0U)
	{
		return 0;
	}
	else
	{
		I2C_GenerateSTART(I2Cx, ENABLE);
		if (wait_flag(I2C_FLAG_SB, SET) != 0)
			goto fail;
	}

	I2C_Send7bitAddress(I2Cx, addr7, I2C_Direction_Receiver);
	if (wait_flag(I2C_FLAG_ADDR, SET) != 0)
		goto fail;
	(void)I2Cx->SR2;

	if (rxLen == 1U)
	{
		I2C_AcknowledgeConfig(I2Cx, DISABLE);
		I2C_GenerateSTOP(I2Cx, ENABLE);
		if (wait_flag(I2C_FLAG_RXNE, SET) != 0)
			goto fail;
		rx[0] = I2C_ReceiveData(I2Cx);
		return 0;
	}

	for (uint16_t i = 0; i < rxLen - 1U; i++)
	{
		if (wait_flag(I2C_FLAG_RXNE, SET) != 0)
			goto fail;
		rx[i] = I2C_ReceiveData(I2Cx);
	}

	I2C_AcknowledgeConfig(I2Cx, DISABLE);
	I2C_GenerateSTOP(I2Cx, ENABLE);
	if (wait_flag(I2C_FLAG_RXNE, SET) != 0)
		goto fail;
	rx[rxLen - 1U] = I2C_ReceiveData(I2Cx);

	I2C_AcknowledgeConfig(I2Cx, ENABLE);
	return 0;

fail:
	I2C_GenerateSTOP(I2Cx, ENABLE);
	i2c_clear_af();
	bus_reset();
	return -1;
}

int I2C_HW_Read(uint8_t addr7, uint8_t *rx, uint16_t rxLen)
{
	return I2C_HW_WriteRead(addr7, (const uint8_t *)0, 0, rx, rxLen);
}
