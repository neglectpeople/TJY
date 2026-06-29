#ifndef ESP_EMQX_H
#define ESP_EMQX_H

#include <stdint.h>

/*
 * ESP8266-01S (AT firmware) -> WiFi -> MQTT AT -> EMQX broker (default port 1883).
 * Required AT commands: AT+MQTTUSERCFG / AT+MQTTCONN / AT+MQTTPUBRAW.
 * Wiring: USART1 (PA9=TX, PA10=RX) -> ESP8266 (see esp8266_uart.h).
 *
 * WiFi / broker / topics are configured in esp_emqx_config.h (or overridden
 * via Keil "Options -> C/C++ -> Define"). The MQTT firmware variant of the
 * ESP8266 AT image is required; reply detection is done by matching strings
 * on the raw RX byte stream (not by parsing line-by-line), to be robust to
 * the chatty +IPD/+MQTT lines.
 *
 * Diagnostics:
 *   ESP_DIAG_STEP_BY_STEP (default 1, in esp_emqx_config.h)
 *       -> emit "[ESP-D] STEP n/N ..." progress logs on USART3.
 *   ESP_MIRROR_USART1_TO_USART3 (in esp8266_uart.h)
 *       -> echo every USART1 TX byte to USART3 for live debugging.
 */
int Emqx_InitBroker(void);
int Emqx_IsReady(void);

/* Publish a UTF-8 JSON payload to MQTT_PUBLISH_TOPIC at QoS 0. */
int Emqx_PublishTelemetryJson(const char *json);

/* Poll USART1 RX for at most max_ms looking for downlink JSON commands
 * arriving on MQTT_CTRL_TOPIC. Parsed values are written into the volatile
 * g_cfg_xxx globals defined in main.c (changes take effect immediately).
 * Safe to call from any task; returns even if no command arrived.
 *
 * Supported JSON fields (send any subset, omitted fields keep their value):
 *   "temp_high_c"        : float    over-temp trigger threshold (degC)
 *   "temp_recover_c"     : float    over-temp release threshold (degC)
 *   "temp_repeat_ms"     : uint32   over-temp re-announce interval (ms),
 *                                   clamped to 1000..3600000 (0 -> 60000)
 *   "ir_repeat_ms"       : uint32   IR voice spacing; with ir_rest_repeat_ms
 *                                   the firmware uses the larger of the two
 *                                   between each "take a rest" TTS (ms)
 *   "ir_rest_after_ms"   : uint32   continuous-block time before "rest" fires
 *   "ir_rest_repeat_ms"  : uint32   "rest" re-announce interval (ms)
 *   "sg90_mode"          : 0|1      0 = auto by IR, 1 = manual angle
 *   "sg90_idle_deg"      : 0..180   idle servo angle
 *   "sg90_alarm_deg"     : 0..180   IR-blocked servo angle
 *   "sg90_manual_deg"    : 0..180   manual servo angle selected by Android
 *   "hcsr04_near_cm"     : 2..400   distance threshold; below this triggers
 *                                   "distance too close, adjust posture"
 *   "near_repeat_ms"     : uint32   "too close" re-announce interval (ms)
 *   "hw269_mode"         : 0|1      0 = auto by ambient light, 1 = manual
 *   "hw269_level"        : 1..3     manual low / mid / high brightness
 *   "tb6612_level"       : 0..3     TB6612 fan: 0=off, 1..3 low/mid/high PWM
 *
 * Returns the number of fields that were actually applied this call
 * (0 = nothing parseable, > 0 = that many fields updated successfully).
 */
int Emqx_PollCtrlDownlink(uint32_t max_ms);
unsigned Emqx_CtrlMsgCount(void);
unsigned Emqx_CtrlApplyCount(void);
int Emqx_CtrlSubscribed(void);
unsigned Emqx_DiagStage(void);
unsigned Emqx_CtrlBufLen(void);
unsigned Emqx_CtrlResyncCount(void);

/* Debug counters (rendered on the OLED): USART1 RX byte count, count of
 * matched ack tokens (e.g. "OK"), last received byte. */
unsigned Emqx_DbgU1RxCount(void);
unsigned Emqx_DbgU1AckCount(void);
unsigned char Emqx_DbgLastRxByte(void);

#endif
