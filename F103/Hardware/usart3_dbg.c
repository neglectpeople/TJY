#include "usart3_dbg.h"

/*
 * USART3 已交给 LU6288 TTS（见 tts_lu6288.c）。
 * 为少改旧调用点，本文件把调试输出实现为空操作。
 * 真实 USART3 初始化与波特率在 Tts_Init() 中完成（9600 8N1）。
 */
void USART3_DBG_Init(void)
{
}

void USART3_SendByte(uint8_t b)
{
	(void)b;
}

void USART3_SendStr(const char *s)
{
	(void)s;
}

void USART3_PrintHex8(uint8_t v)
{
	(void)v;
}
