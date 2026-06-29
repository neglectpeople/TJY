#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "OLED.h"
#include "dht11.h"
#include "ir_through.h"
#include "ldr_adc.h"
#include "hcsr04.h"
#include "hw269_pwm.h"
#include "tb6612_fan.h"
#include "sg90_pwm.h"
#include "esp_emqx.h"
#include "esp8266_uart.h"
#include "usart3_dbg.h"
#include "tts_lu6288.h"
#include <stdio.h>
#include <string.h>

/* Pre-FreeRTOS USART1 self-test: writes via bare-metal HAL so it works
 * before the scheduler is running and does not depend on RTOS primitives. */
static void Boot_USART1_SelfTest(void)
{
	GPIO_InitTypeDef g;
	USART_InitTypeDef u;
	const char *msg = "HELLO_USART1_PA9_BOOT\r\n";
	const char *p;
	unsigned k;
	volatile unsigned long d;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);
	g.GPIO_Pin = GPIO_Pin_9;
	g.GPIO_Speed = GPIO_Speed_50MHz;
	g.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_Init(GPIOA, &g);
	g.GPIO_Pin = GPIO_Pin_10;
	g.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &g);

	USART_StructInit(&u);
	u.USART_BaudRate = 115200;
	u.USART_WordLength = USART_WordLength_8b;
	u.USART_StopBits = USART_StopBits_1;
	u.USART_Parity = USART_Parity_No;
	u.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	u.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART1, &u);
	USART_Cmd(USART1, ENABLE);

	for (k = 0U; k < 8U; k++)
	{
		for (p = msg; *p; p++)
		{
			while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
				;
			USART_SendData(USART1, (uint8_t)*p);
		}
		for (d = 0; d < 200000UL; d++)
			;
	}
	while (USART_GetFlagStatus(USART1, USART_FLAG_TC) == RESET)
		;
}

/*
 * Peripheral / pin map:
 *   OLED       : I2C bit-bang PB6=SCL, PB7=SDA by default; or PB8/PB9 if OLED_I2C_USE_PB89 is defined (see OLED.c).
 *   DHT11      : PB0 (single-wire). DHT11 needs >= 1s between reads.
 *   IR through : OUT -> PA1 (see ir_through.h). Active polarity is
 *                IR_THROUGH_CLEAR_IS_HIGH (=0 on the board in use).
 *   USART3     : PB10=TX, PB11=RX, 9600 8N1, dedicated to LU6288TTS.
 *   LDR        : PA4 / ADC1_CH4 (see ldr_adc.h). Displayed as 0..100%.
 *   HC-SR04    : PA2=Trig, PA3=Echo (see hcsr04.h). Use 5V supply.
 *   SG90       : TIM3_CH1 / PA6 PWM @ 50Hz (see sg90_pwm.h). 5V supply.
 *   HW-269 LED : TIM1_CH1 / PA8 PWM @ 1kHz (see hw269_pwm.h).
 *   TB6612 风扇 : TIM2_CH1 / PA0 PWM @ 20kHz，AIN1=PB1，AIN2=PB12（见 tb6612_fan.h）。
 *   ESP8266-01S: USART1 PA9/PA10, MQTT AT -> EMQX (see esp_emqx_config.h).
 *
 * Sampling cadence is SENSOR_SAMPLE_INTERVAL_MS below; DHT11 needs >= 1s.
 */

#ifndef SENSOR_SAMPLE_INTERVAL_MS
#define SENSOR_SAMPLE_INTERVAL_MS	2000U
#endif

/* MQTT publish cadence. SensorTask samples every SENSOR_SAMPLE_INTERVAL_MS,
 * and we publish once every (EMQX_PUBLISH_INTERVAL_MS / SENSOR_SAMPLE_INTERVAL_MS)
 * samples. Default = publish every 10s (2s sampling x 5). The OLED still refreshes
 * at the sampling rate; only the cloud upload is rate-limited. */
#ifndef EMQX_PUBLISH_INTERVAL_MS
#define EMQX_PUBLISH_INTERVAL_MS	10000U
#endif

/* ====================================================================
 *  Runtime-modifiable thresholds
 *  --------------------------------------------------------------------
 *  Every g_cfg_xxx below is a `volatile` global. SensorTask re-reads
 *  them on each iteration, so changes take effect immediately with no
 *  reboot. The DEFAULT_xxx macros are just the power-on initial values.
 *
 *  Android can update any field over MQTT (see MQTT_CTRL_TOPIC in
 *  esp_emqx_config.h). Example payloads:
 *
 *    {"temp_high_c": 30.0}                    // raise temp alarm
 *    {"ir_rest_repeat_ms": 5000}              // "rest" reminder every 5s
 *    {"hcsr04_near_cm": 50, "near_repeat_ms": 8000}
 *    {"tb6612_level": 2}                       // fan mid speed (0=off, 1..3)
 * ==================================================================== */

#define DEFAULT_TEMP_HIGH_C		35.0f		/* temp >= this triggers "temp too high" */
#define DEFAULT_TEMP_RECOVER_C		33.0f		/* hysteresis: only clear when temp drops below this */
#define DEFAULT_TEMP_REPEAT_MS		60000U		/* re-announce while still hot (see cfg_temp_repeat_ms_safe()) */
#define DEFAULT_IR_REPEAT_MS		3000U		/* IR spacing knob; firmware uses max(this, rest_repeat) between k_rest */
#define DEFAULT_IR_REST_AFTER_MS	5000U		/* IR blocked for >= 5s triggers "take a rest" */
#define DEFAULT_IR_REST_REPEAT_MS	10000U		/* repeat "take a rest" every 10s while still blocked */
#define DEFAULT_HCSR04_NEAR_CM		60U		/* distance < this triggers "too close, adjust posture" */
#define DEFAULT_NEAR_REPEAT_MS		5000U		/* repeat "too close" every 5s while still close */

#define SG90_MODE_AUTO			0U
#define SG90_MODE_MANUAL		1U
#define DEFAULT_SG90_IDLE_DEG		90		/* default / idle angle */
#define DEFAULT_SG90_ALARM_DEG		0		/* angle the servo jumps to when IR beam is blocked */
#define DEFAULT_SG90_MANUAL_DEG		90		/* center angle used by Android manual mode */
#define HW269_MODE_AUTO			0U
#define HW269_MODE_MANUAL		1U
#define DEFAULT_HW269_MODE		HW269_MODE_AUTO
#define DEFAULT_HW269_LEVEL		2U		/* 1=low 2=mid 3=high when in manual mode */
#define DEFAULT_TB6612_LEVEL		0U		/* 0=off, 1..3 = fan low/mid/high */

volatile float    g_cfg_temp_high_c       = DEFAULT_TEMP_HIGH_C;
volatile float    g_cfg_temp_recover_c    = DEFAULT_TEMP_RECOVER_C;
volatile uint32_t g_cfg_temp_repeat_ms    = DEFAULT_TEMP_REPEAT_MS;
volatile uint32_t g_cfg_ir_repeat_ms      = DEFAULT_IR_REPEAT_MS;
volatile uint32_t g_cfg_ir_rest_after_ms  = DEFAULT_IR_REST_AFTER_MS;
volatile uint32_t g_cfg_ir_rest_repeat_ms = DEFAULT_IR_REST_REPEAT_MS;
volatile uint8_t  g_cfg_sg90_mode         = SG90_MODE_AUTO;
volatile uint8_t  g_cfg_sg90_idle_deg     = DEFAULT_SG90_IDLE_DEG;
volatile uint8_t  g_cfg_sg90_alarm_deg    = DEFAULT_SG90_ALARM_DEG;
volatile uint8_t  g_cfg_sg90_manual_deg   = DEFAULT_SG90_MANUAL_DEG;
volatile uint16_t g_cfg_hcsr04_near_cm    = DEFAULT_HCSR04_NEAR_CM;
volatile uint32_t g_cfg_near_repeat_ms    = DEFAULT_NEAR_REPEAT_MS;
volatile uint8_t  g_cfg_hw269_mode        = DEFAULT_HW269_MODE;
volatile uint8_t  g_cfg_hw269_level       = DEFAULT_HW269_LEVEL;
volatile uint8_t  g_cfg_tb6612_level       = DEFAULT_TB6612_LEVEL;

typedef struct
{
	float temp_c;
	float rh_pct;
	uint16_t ldr_raw;
	uint16_t hcsr04_cm;
	uint8_t hcsr04_ok;
	uint8_t dht_ok;
	uint8_t ir_beam;
	uint8_t sg90_deg;
	uint8_t sg90_mode;
	uint8_t sg90_manual_deg;
	uint8_t hw269_mode;
	uint8_t hw269_level;
	uint8_t hw269_pwm_pct;
	uint8_t tb6612_level;
	uint8_t tb6612_pwm_pct;
} emqx_telemetry_t;

static SemaphoreHandle_t xDataMutex;
static QueueHandle_t xEmqxQueue;
static TaskHandle_t xEmqxTaskHandle;

typedef struct
{
	float temp_c;
	float rh_pct;
	uint16_t ldr_raw;
	uint16_t hcsr04_cm;
	int hcsr04_ok;
	uint8_t sg90_deg;
	uint8_t sg90_mode;
	uint8_t sg90_manual_deg;
	uint8_t ir_beam;		/* 1 = beam clear, 0 = blocked */
	uint16_t ir_block_sec;		/* continuous-block seconds (0 when beam is clear) */
	uint8_t hw269_mode;
	uint8_t hw269_level;
	uint8_t hw269_pwm_pct;
	uint8_t tb6612_level;
	uint8_t tb6612_pwm_pct;
	int valid;
} sensor_snapshot_t;

static sensor_snapshot_t g_snap;

static uint8_t hw269_level_to_percent(uint8_t level);
static uint8_t tb6612_level_to_percent(uint8_t level);
static void fmt_one_dec(char *dst, float v);
static void SensorTask(void *arg);
static void DisplayTask(void *arg);
static void EmqxTask(void *arg);

int main(void)
{
	xDataMutex = xSemaphoreCreateMutex();
	xEmqxQueue = xQueueCreate(12U, sizeof(emqx_telemetry_t));
	if (xEmqxQueue == NULL)
	{
		while (1)
		{
		}
	}

	Tts_Init();

	Boot_USART1_SelfTest();

	OLED_Init();
	{
		char boot_msg[] = "BOOT...";
		OLED_ShowString(1, 1, boot_msg);
	}

	{
		/* Give LU6288 enough time to finish its own power-on init before we
		 * push the first frame at it (~200ms). Some TTS modules need
		 * 100..500ms after VCC rises before they will accept serial input. */
		volatile uint32_t __d;
		for (__d = 0; __d < 5000000UL; __d++)
			;
	}

	{
		/* GB2312 开机播报「系统启动完成」的字节序列（system boot complete）：
		 *   系=CF B5  统=CD B3  启=C6 F4  动=B6 AF  完=CD EA  成=B3 C9 */
		static const uint8_t k_boot_done[] = {
			0xCF, 0xB5,  0xCD, 0xB3,  0xC6, 0xF4,
			0xB6, 0xAF,  0xCD, 0xEA,  0xB3, 0xC9
		};
		(void)Tts_SpeakBytes(k_boot_done, sizeof(k_boot_done));
	}

	DHT11_Init();
	IR_Through_Init();
	LDR_ADC_Init();
	Hcsr04_Init();
	HW269_Init();
	HW269_SetBrightnessPercent(0U);
	TB6612_Fan_Init();
	TB6612_Fan_SetSpeedPercent(0U);
	SG90_Init();
	SG90_SetAngleDegrees(90);
	USART3_SendStr("IR-TX PA1 raw=");
	USART3_SendStr(IR_Through_PinIsHigh() ? "H " : "L ");
	USART3_SendStr("beam=");
	USART3_SendStr(IR_Through_Read() ? "1\r\n" : "0\r\n");

	g_snap.valid = 0;
	g_snap.sg90_deg = 90U;
	g_snap.sg90_mode = g_cfg_sg90_mode;
	g_snap.sg90_manual_deg = g_cfg_sg90_manual_deg;
	g_snap.hw269_mode = g_cfg_hw269_mode;
	g_snap.hw269_level = g_cfg_hw269_level;
	g_snap.hw269_pwm_pct = 0U;
	g_snap.tb6612_level = g_cfg_tb6612_level;
	g_snap.tb6612_pwm_pct = 0U;

	xTaskCreate(SensorTask, "sensor", 384, NULL, tskIDLE_PRIORITY + 2, NULL);
	xTaskCreate(DisplayTask, "oled", 384, NULL, tskIDLE_PRIORITY + 1, NULL);
	xTaskCreate(EmqxTask, "emqx", 768, NULL, tskIDLE_PRIORITY + 1, &xEmqxTaskHandle);

	vTaskStartScheduler();

	while (1)
	{
	}
}

/* "休息提醒" repeat spacing: use the larger of MQTT ir_rest_repeat_ms and
 * ir_repeat_ms so both Android knobs affect timing (ir_repeat_ms was stored
 * but unused before). */
static uint32_t ir_rest_voice_spacing_ms(void)
{
	uint32_t a = g_cfg_ir_rest_repeat_ms;
	uint32_t b = g_cfg_ir_repeat_ms;

	if (a == 0U)
		a = DEFAULT_IR_REST_REPEAT_MS;
	if (b == 0U)
		b = DEFAULT_IR_REPEAT_MS;
	return (b > a) ? b : a;
}

/* Guard temp_repeat: 0 would make pdMS_TO_TICKS(0) re-arm every loop; clamp range. */
#define TEMP_REPEAT_MS_MIN		1000U
#define TEMP_REPEAT_MS_MAX		3600000UL

static uint32_t cfg_temp_repeat_ms_safe(void)
{
	uint32_t ms = g_cfg_temp_repeat_ms;

	if (ms == 0U)
		return DEFAULT_TEMP_REPEAT_MS;
	if (ms < TEMP_REPEAT_MS_MIN)
		return TEMP_REPEAT_MS_MIN;
	if (ms > TEMP_REPEAT_MS_MAX)
		return TEMP_REPEAT_MS_MAX;
	return ms;
}

static void SensorTask(void *arg)
{
	const unsigned pub_every_n = (EMQX_PUBLISH_INTERVAL_MS + SENSOR_SAMPLE_INTERVAL_MS / 2U) / SENSOR_SAMPLE_INTERVAL_MS;
	unsigned pub_counter = 0U;
	/* 「温度过高」 GB2312：温=CE C2  度=B6 C8  过=B9 FD  高=B8 DF */
	static const uint8_t k_temp_high[] = { 0xCE, 0xC2, 0xB6, 0xC8, 0xB9, 0xFD, 0xB8, 0xDF };
	/* 「注意休息」 GB2312：注=D7 A2  意=D2 E2  休=D0 DD  息=CF A2 */
	static const uint8_t k_rest[]      = { 0xD7, 0xA2, 0xD2, 0xE2, 0xD0, 0xDD, 0xCF, 0xA2 };
	/* 「距离过近，请调整坐姿」 GB2312 字节：
	 *   距=BE E0  离=C0 EB  过=B9 FD  近=BD FC  ，=A3 AC
	 *   请=C7 EB  调=B5 F7  整=D5 FB  坐=D7 F8  姿=D7 CB
	 * 共 10 个汉字（含一个全角逗号）= 20 字节。 */
	static const uint8_t k_near[]      = {
		0xBE, 0xE0, 0xC0, 0xEB, 0xB9, 0xFD, 0xBD, 0xFC,
		0xA3, 0xAC,
		0xC7, 0xEB, 0xB5, 0xF7, 0xD5, 0xFB, 0xD7, 0xF8, 0xD7, 0xCB
	};

	int   in_temp_high  = 0;	/* 当前是否处于「高温」状态（带滞回） */
	TickType_t next_temp_speak = 0;	/* 允许再次播报「高温」的最早时刻（冷却） */
	uint8_t temp_hi_streak = 0;	/* 连续「>= 高温阈值」的有效采样次数（防抖） */
	uint8_t temp_lo_streak = 0;	/* 连续「< 恢复阈值」的有效采样次数（防抖） */
	int   last_beam     = 1;	/* previous beam reading (1 = clear, 0 = blocked) */
	TickType_t ir_block_start  = 0;	/* start tick of the current continuous block; 0 = not blocked */
	TickType_t next_rest_speak = 0;	/* earliest tick at which "rest" TTS can fire again */
	TickType_t next_near_speak = 0;	/* earliest tick at which "too close" TTS can fire again */
	int   in_near       = 0;	/* 1 = currently inside the "distance too close" state */
	uint8_t servo_deg   = g_cfg_sg90_idle_deg;	/* 当前舵机角度 */
	uint8_t saved_deg   = g_cfg_sg90_idle_deg;	/* 挡光前保存的舵机角度，光束恢复时回到该角度 */

	(void)arg;

	/* Push the servo to its idle angle at task start so saved_deg matches. */
	SG90_SetAngleDegrees(servo_deg);

	vTaskDelay(pdMS_TO_TICKS(SENSOR_SAMPLE_INTERVAL_MS));

	for (;;)
	{
		float t = 0.f;
		float h = 0.f;
		int ok;
		uint16_t ldr_raw_val = 0U;
		uint8_t ambient_light_pct = 0U;
		uint8_t hw269_brightness_pct = 0U;
		uint8_t tb6612_fan_pct = 0U;
		uint16_t dcm = 0U;
		int hr = -1;
		int beam_now;
		TickType_t now;

		ok = (DHT11_Read(&h, &t) == 0);
		if (!ok)
		{
			h = 0.f;
			t = 0.f;
		}

		/* Ultrasonic: read distance only, no longer drives the servo. */
		hr = Hcsr04_ReadCm(&dcm);

		beam_now = IR_Through_Read();		/* 1 = beam clear, 0 = blocked */
		now = xTaskGetTickCount();

		/* If MQTT updated timing cfg while a state is active, refresh the next
		 * speak deadlines; otherwise next_* can stay far in the future with
		 * the old interval until many cycles pass. */
		{
			static uint32_t prev_temp_repeat_ms = 0xFFFFFFFFu;
			static uint32_t prev_near_repeat_ms = 0xFFFFFFFFu;
			static uint32_t prev_ir_voice_gap_ms = 0xFFFFFFFFu;
			uint32_t tr = g_cfg_temp_repeat_ms;
			uint32_t nr = g_cfg_near_repeat_ms;
			uint32_t irgap = ir_rest_voice_spacing_ms();

			if (prev_temp_repeat_ms != tr)
			{
				prev_temp_repeat_ms = tr;
				if (in_temp_high)
					next_temp_speak = now + pdMS_TO_TICKS(cfg_temp_repeat_ms_safe());
			}
			if (prev_near_repeat_ms != nr)
			{
				prev_near_repeat_ms = nr;
				if (in_near)
					next_near_speak = now + pdMS_TO_TICKS(nr ? nr : 1U);
			}
			if (prev_ir_voice_gap_ms != irgap)
			{
				prev_ir_voice_gap_ms = irgap;
				if (beam_now == 0 && ir_block_start != 0)
				{
					uint32_t blocked_ms = (uint32_t)(now - ir_block_start) * (uint32_t)portTICK_PERIOD_MS;

					if (blocked_ms >= g_cfg_ir_rest_after_ms)
						next_rest_speak = now + pdMS_TO_TICKS(irgap ? irgap : 1U);
				}
			}
		}

		if (g_cfg_sg90_mode == SG90_MODE_MANUAL)
		{
			if (servo_deg != g_cfg_sg90_manual_deg)
			{
				servo_deg = g_cfg_sg90_manual_deg;
				SG90_SetAngleDegrees(servo_deg);
			}
			saved_deg = g_cfg_sg90_manual_deg;
		}
		else
		{
			/* Servo / IR coupling:
			 *   beam 1->0 (beam just got blocked): save current angle, then
			 *               drive the servo to g_cfg_sg90_alarm_deg.
			 *   beam 0->1 (beam just cleared): restore the previously saved angle. */
			if (last_beam != 0 && beam_now == 0)
			{
				saved_deg = servo_deg;
				servo_deg = g_cfg_sg90_alarm_deg;
				SG90_SetAngleDegrees(servo_deg);
			}
			else if (last_beam == 0 && beam_now != 0)
			{
				servo_deg = saved_deg;
				SG90_SetAngleDegrees(servo_deg);
			}

			/* Apply runtime servo config changes immediately for the current IR state:
			 *   - when blocked, hold the latest alarm angle
			 *   - when clear, return to the latest idle angle
			 * This avoids waiting for another beam edge before new thresholds show up. */
			if (beam_now == 0)
			{
				saved_deg = g_cfg_sg90_idle_deg;
				if (servo_deg != g_cfg_sg90_alarm_deg)
				{
					servo_deg = g_cfg_sg90_alarm_deg;
					SG90_SetAngleDegrees(servo_deg);
				}
			}
			else
			{
				saved_deg = g_cfg_sg90_idle_deg;
				if (servo_deg != saved_deg)
				{
					servo_deg = saved_deg;
					SG90_SetAngleDegrees(servo_deg);
				}
			}
		}

		ldr_raw_val = LDR_ADC_ReadAverage();
		/* This board's light UI uses the inverted percentage scale:
		 * bigger percent = brighter ambient, so auto LED must dim as it rises. */
		ambient_light_pct = LDR_ADC_InvertedPercent(ldr_raw_val);
		if (g_cfg_hw269_mode == HW269_MODE_MANUAL)
			hw269_brightness_pct = hw269_level_to_percent(g_cfg_hw269_level);
		else
			hw269_brightness_pct = (uint8_t)(100U - ambient_light_pct);
		HW269_SetBrightnessPercent(hw269_brightness_pct);

		tb6612_fan_pct = tb6612_level_to_percent(g_cfg_tb6612_level);
		TB6612_Fan_SetSpeedPercent(tb6612_fan_pct);

		/* Atomically publish this round of samples into g_snap. */
		if (xSemaphoreTake(xDataMutex, portMAX_DELAY) == pdTRUE)
		{
			g_snap.ldr_raw    = ldr_raw_val;
			g_snap.hcsr04_ok  = (hr == 0);
			g_snap.hcsr04_cm  = (hr == 0) ? dcm : 0U;
			g_snap.sg90_deg   = servo_deg;
			g_snap.sg90_mode = g_cfg_sg90_mode;
			g_snap.sg90_manual_deg = g_cfg_sg90_manual_deg;
			g_snap.hw269_mode = g_cfg_hw269_mode;
			g_snap.hw269_level = g_cfg_hw269_level;
			g_snap.hw269_pwm_pct = hw269_brightness_pct;
			g_snap.tb6612_level = g_cfg_tb6612_level;
			g_snap.tb6612_pwm_pct = tb6612_fan_pct;
			if (ok)
			{
				g_snap.temp_c = t;
				g_snap.rh_pct = h;
				g_snap.valid  = 1;
			}
			xSemaphoreGive(xDataMutex);
		}

		/* Continuous-block duration: accumulate while blocked, reset on clear. */
		{
			uint32_t block_ms_local;
			uint16_t block_sec_local;

			if (beam_now == 0)
			{
				if (ir_block_start == 0)
					ir_block_start = now;
				block_ms_local = (uint32_t)(now - ir_block_start) * (uint32_t)portTICK_PERIOD_MS;
			}
			else
			{
				/* Beam just cleared: zero the block-start tick, but do NOT
				 * clear next_rest_speak. The 10s cooldown must survive a
				 * brief un-block (finger twitch or IR glitch); otherwise
				 * "take a rest" can fire back-to-back. */
				ir_block_start = 0;
				block_ms_local = 0U;
			}
			block_sec_local = (uint16_t)((block_ms_local / 1000U) > 65535U ? 65535U : block_ms_local / 1000U);

			if (xSemaphoreTake(xDataMutex, portMAX_DELAY) == pdTRUE)
			{
				g_snap.ir_beam = beam_now ? 1U : 0U;
				g_snap.ir_block_sec = block_sec_local;
				xSemaphoreGive(xDataMutex);
			}
		}

		pub_counter++;
		if (pub_every_n == 0U || pub_counter >= pub_every_n)
		{
			emqx_telemetry_t tx;

			pub_counter = 0U;
			tx.temp_c = t;
			tx.rh_pct = h;
			tx.ldr_raw = ldr_raw_val;
			tx.hcsr04_cm = dcm;
			tx.hcsr04_ok = (hr == 0) ? 1U : 0U;
			tx.dht_ok = ok ? 1U : 0U;
			tx.ir_beam = beam_now ? 1U : 0U;
			tx.sg90_deg = servo_deg;
			tx.sg90_mode = g_cfg_sg90_mode;
			tx.sg90_manual_deg = g_cfg_sg90_manual_deg;
			tx.hw269_mode = g_cfg_hw269_mode;
			tx.hw269_level = g_cfg_hw269_level;
			tx.hw269_pwm_pct = hw269_brightness_pct;
			tx.tb6612_level = g_cfg_tb6612_level;
			tx.tb6612_pwm_pct = tb6612_fan_pct;
			if (xQueueSend(xEmqxQueue, &tx, 0) == pdTRUE && xEmqxTaskHandle != NULL)
				xTaskNotifyGive(xEmqxTaskHandle);
		}

		last_beam = beam_now;

		/* IR beam continuously blocked: when the accumulated block time
		 * reaches g_cfg_ir_rest_after_ms, fire "take a rest", then repeat
		 * every g_cfg_ir_rest_repeat_ms while still blocked. */
		if (beam_now == 0 && ir_block_start != 0)
		{
			uint32_t blocked_ms = (uint32_t)(now - ir_block_start) * (uint32_t)portTICK_PERIOD_MS;
			if (blocked_ms >= g_cfg_ir_rest_after_ms && now >= next_rest_speak)
			{
				(void)Tts_SpeakBytes(k_rest, sizeof(k_rest));
				next_rest_speak = now + pdMS_TO_TICKS(ir_rest_voice_spacing_ms());
			}
		}

		/* Distance-too-close: only when HC-SR04 read is valid AND dcm < g_cfg_hcsr04_near_cm.
		 * Hysteresis: enter "near" at threshold, leave only when dcm >= threshold + 5cm,
		 * so a measurement that hovers right at the threshold won't trigger every cycle.
		 * Repeat interval = g_cfg_near_repeat_ms (default 5s). */
		if (hr == 0)
		{
			uint16_t th_in  = g_cfg_hcsr04_near_cm;
			uint16_t th_out = (uint16_t)(th_in + 5U);
			if (!in_near && dcm < th_in)
			{
				in_near = 1;
				(void)Tts_SpeakBytes(k_near, sizeof(k_near));
				next_near_speak = now + pdMS_TO_TICKS(g_cfg_near_repeat_ms);
			}
			else if (in_near && dcm >= th_out)
			{
				in_near = 0;
			}
			else if (in_near && now >= next_near_speak)
			{
				(void)Tts_SpeakBytes(k_near, sizeof(k_near));
				next_near_speak = now + pdMS_TO_TICKS(g_cfg_near_repeat_ms);
			}
		}

		/* Over-temp: hysteresis + debounce (2 consecutive OK samples) so a noisy
		 * DHT11 reading around 33..36C does not re-trigger the *first* alert
		 * every few seconds (that looked like temp_repeat_ms was ignored). */
		if (ok)
		{
			if (t >= g_cfg_temp_high_c)
				temp_hi_streak = (uint8_t)((temp_hi_streak < 255) ? (temp_hi_streak + 1U) : 255U);
			else
				temp_hi_streak = 0U;

			if (t < g_cfg_temp_recover_c)
				temp_lo_streak = (uint8_t)((temp_lo_streak < 255) ? (temp_lo_streak + 1U) : 255U);
			else
				temp_lo_streak = 0U;

			if (!in_temp_high && temp_hi_streak >= 2U)
			{
				in_temp_high = 1;
				temp_hi_streak = 0U;
				temp_lo_streak = 0U;
				(void)Tts_SpeakBytes(k_temp_high, sizeof(k_temp_high));
				next_temp_speak = now + pdMS_TO_TICKS(cfg_temp_repeat_ms_safe());
			}
			else if (in_temp_high && temp_lo_streak >= 2U)
			{
				in_temp_high = 0;	/* 温度回落，清除「高温」状态（低于恢复阈值） */
				temp_hi_streak = 0U;
				temp_lo_streak = 0U;
			}
			else if (in_temp_high && now >= next_temp_speak)
			{
				(void)Tts_SpeakBytes(k_temp_high, sizeof(k_temp_high));
				next_temp_speak = now + pdMS_TO_TICKS(cfg_temp_repeat_ms_safe());
			}
		}

		vTaskDelay(pdMS_TO_TICKS(SENSOR_SAMPLE_INTERVAL_MS));
	}
}

static void EmqxTask(void *arg)
{
	TickType_t next_init = 0;

	(void)arg;
	xEmqxTaskHandle = xTaskGetCurrentTaskHandle();
	Esp8266_SetRxNotifyTask(xEmqxTaskHandle);
	vTaskDelay(pdMS_TO_TICKS(2500));

	for (;;)
	{
		emqx_telemetry_t msg;

		if (!Emqx_IsReady())
		{
			if (xTaskGetTickCount() >= next_init)
			{
				(void)Emqx_InitBroker();
				next_init = xTaskGetTickCount() + pdMS_TO_TICKS(30000);
			}
			vTaskDelay(pdMS_TO_TICKS(200));
			continue;
		}

		/* Process anything already buffered before deciding whether to sleep. */
		(void)Emqx_PollCtrlDownlink(0U);

		if (xQueueReceive(xEmqxQueue, &msg, 0) == pdTRUE)
		{
			/* Even when telemetry is pending, drain downlink first so Android
			 * commands are handled ahead of the next publish. */
			(void)Emqx_PollCtrlDownlink(20U);
		}
		else
		{
			/* Sleep until either USART1 RX IRQ or SensorTask notifies us. This
			 * removes the long 50/900ms polling windows that were losing ctrl
			 * frames under concurrent telemetry traffic. */
			(void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));
			(void)Emqx_PollCtrlDownlink(20U);
			continue;
		}

		{
			char js[448];
			uint8_t lp = LDR_ADC_InvertedPercent(msg.ldr_raw);
			size_t n = 0U;

			n += (size_t)snprintf(js + n, sizeof(js) - n, "{\"dht_ok\":%u,",
					      (unsigned)msg.dht_ok);
			if (msg.dht_ok)
				n += (size_t)snprintf(js + n, sizeof(js) - n,
						     "\"t_c\":%.1f,\"rh_pct\":%.1f,",
						     msg.temp_c, msg.rh_pct);
			else
				n += (size_t)snprintf(js + n, sizeof(js) - n,
						     "\"t_c\":null,\"rh_pct\":null,");
			n += (size_t)snprintf(js + n, sizeof(js) - n,
					      "\"ldr_raw\":%u,\"ldr_pct_inv\":%u,"
					      "\"dist_cm\":%u,\"dist_ok\":%u,"
					      "\"ir_beam\":%u,\"srv_deg\":%u,"
					      "\"sg90_mode\":%u,\"sg90_manual_deg\":%u,"
					      "\"hw269_mode\":%u,\"hw269_level\":%u,\"hw269_pct\":%u,"
					      "\"tb6612_level\":%u,\"tb6612_pct\":%u}",
					      (unsigned)msg.ldr_raw, (unsigned)lp,
					      (unsigned)msg.hcsr04_cm,
					      (unsigned)msg.hcsr04_ok,
					      (unsigned)msg.ir_beam,
					      (unsigned)msg.sg90_deg,
					      (unsigned)msg.sg90_mode,
					      (unsigned)msg.sg90_manual_deg,
					      (unsigned)msg.hw269_mode,
					      (unsigned)msg.hw269_level,
					      (unsigned)msg.hw269_pwm_pct,
					      (unsigned)msg.tb6612_level,
					      (unsigned)msg.tb6612_pwm_pct);
			if (Emqx_PublishTelemetryJson(js) != 0)
				next_init = xTaskGetTickCount();
		}
	}
}

static void DisplayTask(void *arg)
{
	(void)arg;
	char row1[20];
	char row3_dbg[20];
	char line_ir_sv[20];
	char bot_line[24];

	for (;;)
	{
		sensor_snapshot_t copy;

		memset(&copy, 0, sizeof(copy));
		if (xSemaphoreTake(xDataMutex, portMAX_DELAY) == pdTRUE)
		{
			copy = g_snap;
			xSemaphoreGive(xDataMutex);
		}

		{
			unsigned ready = Emqx_IsReady() ? 1U : 0U;
			unsigned diag_stage = Emqx_DiagStage();
			unsigned ctrl_msg_cnt = Emqx_CtrlMsgCount();
			unsigned ctrl_apply_cnt = Emqx_CtrlApplyCount();
			unsigned ctrl_buf_len = Emqx_CtrlBufLen();
			unsigned ctrl_resync = Emqx_CtrlResyncCount();
			unsigned ctrl_sub_ok = Emqx_CtrlSubscribed() ? 1U : 0U;
			unsigned u1_rx = Emqx_DbgU1RxCount();
			uint16_t near_cm = g_cfg_hcsr04_near_cm;
			if (diag_stage > 9U)
				diag_stage = 9U;
			if (ctrl_msg_cnt > 9U)
				ctrl_msg_cnt = 9U;
			if (ctrl_apply_cnt > 9U)
				ctrl_apply_cnt = 9U;
			if (ctrl_buf_len > 999U)
				ctrl_buf_len = 999U;
			if (ctrl_resync > 99U)
				ctrl_resync = 99U;
			u1_rx %= 1000U;
			(void)snprintf(row3_dbg, sizeof(row3_dbg),
				       "U%03u B%03u R%02u",
				       u1_rx,
				       ctrl_buf_len,
				       ctrl_resync);
			if (copy.hcsr04_ok)
				(void)snprintf(bot_line, sizeof(bot_line),
					       "R%uS%uQ%u N%03u C%u/%u",
					       ready,
					       diag_stage,
					       ctrl_sub_ok,
					       (unsigned)near_cm,
					       ctrl_msg_cnt,
					       ctrl_apply_cnt);
			else
				(void)snprintf(bot_line, sizeof(bot_line),
					       "R%uS%uQ%u N%03u C%u/%u",
					       ready,
					       diag_stage,
					       ctrl_sub_ok,
					       (unsigned)near_cm,
					       ctrl_msg_cnt,
					       ctrl_apply_cnt);
		}

		OLED_Clear();
		{
			/* OLED line 2: prominently show IR state, block seconds, servo angle.
			 *   IR:OK   = beam clear (beam_now = 1)
			 *   IR:BLK  = beam blocked (beam_now = 0); B field counts seconds up.
			 *   B%03u   = continuous-block seconds (000 when clear, capped at 999).
			 *   S%03u   = current SG90 angle.
			 * Total 16 chars to exactly fill one OLED line. */
			const char *ir_tag = copy.ir_beam ? "IR:OK " : "IR:BLK";
			(void)snprintf(line_ir_sv, sizeof(line_ir_sv),
				       "%s B%03u S%03u",
				       ir_tag,
				       (unsigned)(copy.ir_block_sec > 999U ? 999U : copy.ir_block_sec),
				       (unsigned)copy.sg90_deg);
			OLED_ShowString(2, 1, line_ir_sv);
		}
		if (copy.valid)
		{
			char numt[12];

			fmt_one_dec(numt, copy.temp_c);
			strcpy(row1, "T:");
			strcat(row1, numt);
			strcat(row1, "C");
			OLED_ShowString(1, 1, row1);
			OLED_ShowString(3, 1, row3_dbg);
		}
		else
		{
			OLED_ShowString(1, 1, "T:--.-C");
			OLED_ShowString(3, 1, row3_dbg);
		}

		OLED_ShowString(4, 1, bot_line);

		vTaskDelay(pdMS_TO_TICKS(300));
	}
}

static uint8_t hw269_level_to_percent(uint8_t level)
{
	switch (level)
	{
	case 1U:
		return 33U;
	case 2U:
		return 66U;
	case 3U:
		return 100U;
	default:
		return 66U;
	}
}

static uint8_t tb6612_level_to_percent(uint8_t level)
{
	if (level == 0U)
		return 0U;
	return hw269_level_to_percent(level);
}

static void fmt_one_dec(char *dst, float v)
{
	int neg = (v < 0.f);
	char *p = dst;
	int ip;
	int frac;

	if (neg)
		v = -v;
	ip = (int)v;
	frac = (int)((v - (float)ip) * 10.f + 0.5f);
	if (frac >= 10)
	{
		ip++;
		frac = 0;
	}
	if (neg)
		*p++ = '-';
	if (ip >= 100)
		*p++ = (char)('0' + (ip / 100) % 10);
	if (ip >= 10)
		*p++ = (char)('0' + (ip / 10) % 10);
	*p++ = (char)('0' + ip % 10);
	*p++ = '.';
	*p++ = (char)('0' + frac);
	*p = '\0';
}
