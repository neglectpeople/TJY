#ifndef TTS_LU6288_H
#define TTS_LU6288_H

#include <stdint.h>
#include <stddef.h>

/*
 * LU6288TTS 语音合成模块（"<G>" 文本协议）。
 * 硬件：USART3（PB10=TX→模块 RX、PB11=RX←模块 TX，可选 Busy）。固定 9600 8N1。
 *
 * 协议：ASCII 前缀 + GB2312 文本 + 行结束符。
 *   "<G>" + <GB2312 文本> + "\r\n"
 *   例如朗读「你好」："<G>你好\r\n"  -->  3C 47 3E C4 E3 BA C3 0D 0A
 *
 * BUSY：可选同步脚。默认 LU6288 BUSY 不接（TTS_USE_BUSY_PIN=0）。
 *       若需 BUSY：勿用 PB12（TB6612 AIN2 默认占用），请接到其它 GPIO 并在 tts_lu6288.c 里改引脚。
 */

#ifndef TTS_BAUD
#define TTS_BAUD	9600U
#endif

/* 1=开启 BUSY 同步等待（引脚见 tts_lu6288.c，默认 PB12 与 TB6612 冲突勿开启）；0=不接 BUSY */
#ifndef TTS_USE_BUSY_PIN
#define TTS_USE_BUSY_PIN	0
#endif

void Tts_Init(void);

/* 朗读以 \0 结尾的 GB2312 字符串。返回 0=已发出，-1=参数错误。
 * 注意：依赖源文件/工程为 GB2312/ANSI 时字面量才正确；UTF-8 工程请用 Tts_SpeakBytes。 */
int Tts_Speak(const char *gb2312_text);

/* 朗读显式 GB2312 字节数组（不依赖源文件编码）。 */
int Tts_SpeakBytes(const uint8_t *bytes, unsigned len);

/* OLED 等调试用：已成功发出的语音帧计数 */
unsigned Tts_DbgSpeakCount(void);

#endif
