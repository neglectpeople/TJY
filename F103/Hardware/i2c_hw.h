#ifndef I2C_HW_H
#define I2C_HW_H

#include <stdint.h>

/*
 * 硬件 I2C1 引脚（与 OLED.c 软件 I2C 默认脚重叠时，请勿在同一工程里同时初始化两者）。
 * 默认：I2C1_SCL=PB6, I2C1_SDA=PB7。
 * 若 OLED 已占用 PB6/PB7，可把本驱动改到 PB8/PB9：在 Keil 预定义里加 I2C1_USE_REMAP=1
 *（此时 I2C 使用 PB8=SCL、PB9=SDA，与 OLED 仍冲突时需只保留一种总线主控）。
 */
#ifndef I2C1_USE_REMAP
#define I2C1_USE_REMAP	0
#endif

void I2C_HW_Init(void);

/* 仅发地址+写方向，从机应答返回 0（无数据字节） */
int I2C_HW_IsAddrAck(uint8_t addr7);

/* 7-bit address. Returns 0 on success. */
int I2C_HW_Write(uint8_t addr7, const uint8_t *data, uint16_t len);

/* Write then read (repeated START). Returns 0 on success. */
int I2C_HW_WriteRead(uint8_t addr7,
		     const uint8_t *tx, uint16_t txLen,
		     uint8_t *rx, uint16_t rxLen);

/* Read-only (START + addr R + bytes). Returns 0 on success. */
int I2C_HW_Read(uint8_t addr7, uint8_t *rx, uint16_t rxLen);

#endif
