#include "esp_emqx.h"
#include "esp8266_uart.h"
#include "esp_emqx_config.h"
#include "usart3_dbg.h"
#include "tts_lu6288.h"
#include "stm32f10x.h"
#include "stm32f10x_usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Debug: [ESP] normal log; [ESP-D] step-by-step when ESP_DIAG_STEP_BY_STEP=1 in esp_emqx_config.h.
 */
#define ESP8266_MQTT_LINK_ID	0

static int s_ready;
static int s_announced_once;	/* TTS "network connected" only plays once per fresh MQTT link */
static volatile unsigned s_dbg_u1_rx_count;
static volatile unsigned s_dbg_u1_ack_count;
static volatile unsigned char s_dbg_u1_last_byte;
static char     s_ctrl_buf[1024];
static size_t   s_ctrl_len;
static unsigned s_ctrl_msg_count;
static unsigned s_ctrl_apply_count;
static unsigned s_ctrl_resync_count;
static int      s_ctrl_subscribed;
static unsigned s_diag_stage;

unsigned Emqx_DbgU1RxCount(void)
{
	return s_dbg_u1_rx_count;
}

unsigned Emqx_DbgU1AckCount(void)
{
	return s_dbg_u1_ack_count;
}

unsigned char Emqx_DbgLastRxByte(void)
{
	return s_dbg_u1_last_byte;
}

int Emqx_CtrlSubscribed(void)
{
	return s_ctrl_subscribed;
}

unsigned Emqx_DiagStage(void)
{
	return s_diag_stage;
}

unsigned Emqx_CtrlBufLen(void)
{
	return (unsigned)s_ctrl_len;
}

unsigned Emqx_CtrlResyncCount(void)
{
	return s_ctrl_resync_count;
}

#if ESP_DIAG_STEP_BY_STEP
static void diag_hdr(unsigned step, unsigned total, const char *title)
{
	char line[96];

	(void)snprintf(line, sizeof(line), "\r\n[ESP-D] --- STEP %u/%u: %s ---\r\n", step, total, title);
	USART3_SendStr(line);
}

static void diag_ok(const char *detail)
{
	USART3_SendStr("[ESP-D]   => OK");
	if (detail && detail[0])
	{
		USART3_SendStr(" (");
		USART3_SendStr(detail);
		USART3_SendStr(")");
	}
	USART3_SendStr("\r\n");
}

static void diag_fail(const char *what_to_check)
{
	USART3_SendStr("[ESP-D]   => FAIL - ");
	USART3_SendStr(what_to_check);
	USART3_SendStr("\r\n");
}

static void diag_usart1_sr(void)
{
	char msg[56];

	(void)snprintf(msg, sizeof(msg), "[ESP-D] USART1->SR=0x%04lX\r\n",
		       (unsigned long)(USART1->SR & 0xFFFFU));
	USART3_SendStr(msg);
}

/*
 * Only sniff USART1 RX here; do NOT send AT in this step. STEP4 is the first
 * place we issue AT, so the OK reply is not consumed early.
 * Set ESP_DIAG_USART1_TX_PATTERN=1 if you want a PA9 TX test pattern instead. */

static void diag_at_sniff(uint32_t sniff_ms)
{
	uint8_t raw[384];
	size_t n = 0;
	TickType_t end;

	Esp8266_UartDrainMs(150U);
	USART3_SendStr("[ESP-D] RX sniff only (no AT TX here; STEP4 sends first AT)\r\n");
	end = xTaskGetTickCount() + pdMS_TO_TICKS(sniff_ms);
	while (xTaskGetTickCount() < end && n + 1U < sizeof(raw))
	{
		uint8_t c;

		if (!Esp8266_RecvByte(&c, 25U))
			continue;
		raw[n++] = c;
	}
	raw[n] = '\0';

	USART3_SendStr("[ESP-D] RX len=");
	{
		char tmp[12];
		(void)snprintf(tmp, sizeof(tmp), "%u", (unsigned)n);
		USART3_SendStr(tmp);
	}
	USART3_SendStr(" HEX=");
	{
		size_t i;
		char hx[8];

		for (i = 0U; i < n && i < 96U; i++)
		{
			(void)snprintf(hx, sizeof(hx), "%02X ", raw[i]);
			USART3_SendStr(hx);
		}
		if (n > 96U)
			USART3_SendStr("...");
	}
	USART3_SendStr("\r\n[ESP-D] RX ASCII=");
	{
		size_t i;

		for (i = 0U; i < n && i < 160U; i++)
		{
			uint8_t c = raw[i];

			if (c >= 32U && c < 127U)
				USART3_SendByte(c);
			else
				USART3_SendStr(".");
		}
	}
	USART3_SendStr("\r\n");

	if (n == 0U)
		diag_ok("RX silent (normal before STEP4 AT)");
	else
	{
		USART3_SendStr("[ESP-D]   => stray RX bytes (noise or ESP boot text); see HEX above\r\n");
		diag_ok("RX sniff done");
	}
}
#else
#define diag_hdr(a, b, c)	((void)0)
#define diag_ok(x)		((void)0)
#define diag_fail(x)		((void)0)
#define diag_usart1_sr()	((void)0)
#define diag_at_sniff(ms)	((void)0)
#endif

/* Back off before retrying: drain the bus for a moment so a late OK has time to arrive. */
static void at_retry_backoff(unsigned attempt_1based)
{
	char msg[48];

	vTaskDelay(pdMS_TO_TICKS(ESP_AT_RETRY_GAP_MS));
	if (attempt_1based > 1U)
	{
		(void)snprintf(msg, sizeof(msg), "[ESP] retry #%u\r\n", attempt_1based);
		USART3_SendStr(msg);
	}
}

static int rx_cache_matches_ack(const char *cache, const char *ack)
{
	if (!cache || !ack || !ack[0])
		return 0;
	if (strcmp(ack, "OK") == 0)
		return (strstr(cache, "OK") != NULL || strstr(cache, "ok") != NULL);
	return strstr(cache, ack) != NULL;
}

static void esp_dump_rx_cache(const char *title, const uint8_t *cache, size_t clen)
{
	size_t i;

	USART3_SendStr(title);
	if (clen == 0U)
	{
		USART3_SendStr(" (no bytes received on USART1 RX)\r\n");
		return;
	}
	USART3_SendStr(" len=");
	{
		char tmp[16];
		(void)snprintf(tmp, sizeof(tmp), "%u HEX=", (unsigned)clen);
		USART3_SendStr(tmp);
	}
	for (i = 0U; i < clen && i < 128U; i++)
	{
		char hx[8];
		(void)snprintf(hx, sizeof(hx), "%02X ", cache[i]);
		USART3_SendStr(hx);
	}
	if (clen > 128U)
		USART3_SendStr("...");
	USART3_SendStr(" | ASCII:");
	for (i = 0U; i < clen && i < 200U; i++)
	{
		uint8_t c = cache[i];

		if (c >= 32U && c < 127U)
			USART3_SendByte(c);
		else
			USART3_SendStr(".");
	}
	USART3_SendStr("\r\n");
}

/* Keep a copy of all USART1 RX bytes so async +MQTTSUBRECV payloads are
 * still available even if they arrive while another path is waiting for
 * an AT ack such as "OK" or ">". */
static void ctrl_append_rx_byte(uint8_t c)
{
	if (s_ctrl_len + 1U >= sizeof(s_ctrl_buf))
	{
		char *keep = strstr(s_ctrl_buf + sizeof(s_ctrl_buf) / 2U, "+MQTTSUBRECV:");
		size_t drop = keep ? (size_t)(keep - s_ctrl_buf) : sizeof(s_ctrl_buf) / 2U;
		memmove(s_ctrl_buf, s_ctrl_buf + drop, s_ctrl_len - drop);
		s_ctrl_len -= drop;
	}
	s_ctrl_buf[s_ctrl_len++] = (char)c;
	s_ctrl_buf[s_ctrl_len] = '\0';
}

static void ctrl_drop_prefix(size_t n)
{
	if (n == 0U)
		return;
	if (n >= s_ctrl_len)
	{
		s_ctrl_len = 0U;
		s_ctrl_buf[0] = '\0';
		return;
	}
	memmove(s_ctrl_buf, s_ctrl_buf + n, s_ctrl_len - n);
	s_ctrl_len -= n;
	s_ctrl_buf[s_ctrl_len] = '\0';
}

static int ctrl_resync_from(char *head, size_t stale_limit)
{
	size_t avail = s_ctrl_len - (size_t)(head - s_ctrl_buf);
	char *next = strstr(head + 1, "+MQTTSUBRECV:");

	if (next)
	{
		s_ctrl_resync_count++;
		ctrl_drop_prefix((size_t)(next - s_ctrl_buf));
		return 1;
	}
	if (head != s_ctrl_buf)
	{
		s_ctrl_resync_count++;
		ctrl_drop_prefix((size_t)(head - s_ctrl_buf));
		return 1;
	}
	if (avail > stale_limit)
	{
		s_ctrl_resync_count++;
		ctrl_drop_prefix(1U);
		return 1;
	}
	return 0;
}

static int ctrl_extract_payload_line(char *head,
				     char **payload_out,
				     size_t *payload_len_out,
				     size_t *consumed_out)
{
	char *line_end;
	char *p;
	int comma_count = 0;

	line_end = strstr(head, "\r\n");
	if (!line_end)
	{
		line_end = strchr(head, '\n');
		if (!line_end)
			return 0;
	}

	p = head;
	while (*p && p < line_end && comma_count < 3)
	{
		if (*p == ',')
			comma_count++;
		p++;
	}
	if (comma_count < 3 || p >= line_end)
		return -1;

	while (p < line_end && (*p == ' ' || *p == '"'))
		p++;
	while (line_end > p &&
	       (line_end[-1] == '"' || line_end[-1] == ' ' ||
		line_end[-1] == '\r' || line_end[-1] == '\n'))
	{
		line_end--;
	}
	if (line_end <= p)
		return -1;

	*payload_out = p;
	*payload_len_out = (size_t)(line_end - p);
	*consumed_out = (size_t)(line_end - head);
	if (line_end[0] == '\r' && line_end[1] == '\n')
		*consumed_out += 2U;
	else if (line_end[0] == '\n')
		*consumed_out += 1U;
	return 1;
}

/* Drain USART1 RX for a short window but preserve every byte into s_ctrl_buf,
 * because +MQTTSUBRECV may arrive asynchronously while we are only trying to
 * clear late AT acks such as trailing OK/\r\n. */
static void ctrl_preserve_uart_drain_ms(uint32_t ms)
{
	TickType_t end;

	if (ms == 0U)
		return;
	end = xTaskGetTickCount() + pdMS_TO_TICKS(ms);
	while (xTaskGetTickCount() < end)
	{
		uint8_t c;
		if (Esp8266_RecvByte(&c, 5U))
		{
			s_dbg_u1_rx_count++;
			s_dbg_u1_last_byte = c;
			ctrl_append_rx_byte(c);
		}
		else
			vTaskDelay(1);
	}
}

static int local_wait_string_capture(const char *str,
				     uint32_t timeout_ms,
				     char *snapshot,
				     size_t snapshot_cap)
{
	uint8_t cache[512];
	size_t clen = 0;
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

	if (snapshot && snapshot_cap > 0U)
		snapshot[0] = '\0';

	if (!str || !str[0])
		return 1;
	USART3_SendStr("[ESP-D] wait '");
	USART3_SendStr(str);
	USART3_SendStr("' begin (USART3 will mirror each USART1 byte: 'RX<' xx)\r\n");
	while (xTaskGetTickCount() < end)
	{
		uint8_t c;

		if (!Esp8266_RecvByte(&c, 35U))
			continue;
		s_dbg_u1_rx_count++;
		s_dbg_u1_last_byte = c;
		ctrl_append_rx_byte(c);
		/* Echo every received USART1 byte to USART3 (HEX + printable ASCII) live. */
		{
			char hx[12];
			(void)snprintf(hx, sizeof(hx), "RX<%02X", c);
			USART3_SendStr(hx);
			if (c >= 32U && c < 127U)
			{
				USART3_SendStr("(");
				USART3_SendByte(c);
				USART3_SendStr(") ");
			}
			else
				USART3_SendStr(" ");
		}
		if (clen + 1U < sizeof(cache))
		{
			cache[clen++] = c;
			cache[clen] = '\0';
		}
		else
		{
			memmove(cache, cache + 128U, clen - 128U);
			clen -= 128U;
			cache[clen++] = c;
			cache[clen] = '\0';
		}
		if (strstr((char *)cache, "ERROR") != NULL)
		{
			if (snapshot && snapshot_cap > 0U)
			{
				size_t copy_n = clen;
				if (copy_n >= snapshot_cap)
					copy_n = snapshot_cap - 1U;
				memcpy(snapshot, cache, copy_n);
				snapshot[copy_n] = '\0';
			}
			USART3_SendStr("\r\n[ESP] ERR: RX contains ERROR\r\n");
			esp_dump_rx_cache("[ESP-D] ", cache, clen);
			return 0;
		}
		if (rx_cache_matches_ack((char *)cache, str))
		{
			s_dbg_u1_ack_count++;
			if (snapshot && snapshot_cap > 0U)
			{
				size_t copy_n = clen;
				if (copy_n >= snapshot_cap)
					copy_n = snapshot_cap - 1U;
				memcpy(snapshot, cache, copy_n);
				snapshot[copy_n] = '\0';
			}
			USART3_SendStr("\r\n[ESP-D] match!\r\n");
			return 1;
		}
	}
	if (snapshot && snapshot_cap > 0U)
	{
		size_t copy_n = clen;
		if (copy_n >= snapshot_cap)
			copy_n = snapshot_cap - 1U;
		memcpy(snapshot, cache, copy_n);
		snapshot[copy_n] = '\0';
	}
	USART3_SendStr("\r\n[ESP] ERR: wait substring TIMEOUT need: ");
	USART3_SendStr(str);
	USART3_SendStr("\r\n");
	esp_dump_rx_cache("[ESP-D] timeout snapshot USART1 RX: ", cache, clen);
	{
		char m[40];
		(void)snprintf(m, sizeof(m), "[ESP-D] dropped=%lu\r\n",
			       (unsigned long)Esp8266_RxDropped());
		USART3_SendStr(m);
	}
	return 0;
}

static int local_wait_string(const char *str, uint32_t timeout_ms)
{
	return local_wait_string_capture(str, timeout_ms, NULL, 0U);
}

static int local_send_at_cmd(const char *cmd, const char *ack, uint32_t timeout_ms)
{
	int ok;

	if (ESP_AT_PRE_CMD_DRAIN_MS > 0U)
		ctrl_preserve_uart_drain_ms(ESP_AT_PRE_CMD_DRAIN_MS);
	USART3_SendStr("[ESP] >> ");
	USART3_SendStr(cmd);
	USART3_SendStr("\r\n");
	Esp8266_SendStr(cmd);
	Esp8266_SendStr("\r\n");
	vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
	ok = local_wait_string(ack, timeout_ms);
	if (ok)
	{
		vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
		ctrl_preserve_uart_drain_ms(ESP_AT_POST_ACK_DRAIN_MS);
	}
	return ok;
}

static int local_send_at_cmd_capture(const char *cmd,
				     const char *ack,
				     uint32_t timeout_ms,
				     char *snapshot,
				     size_t snapshot_cap)
{
	int ok;

	if (snapshot && snapshot_cap > 0U)
		snapshot[0] = '\0';
	if (ESP_AT_PRE_CMD_DRAIN_MS > 0U)
		ctrl_preserve_uart_drain_ms(ESP_AT_PRE_CMD_DRAIN_MS);
	USART3_SendStr("[ESP] >> ");
	USART3_SendStr(cmd);
	USART3_SendStr("\r\n");
	Esp8266_SendStr(cmd);
	Esp8266_SendStr("\r\n");
	vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
	ok = local_wait_string_capture(ack, timeout_ms, snapshot, snapshot_cap);
	if (ok)
	{
		vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
		ctrl_preserve_uart_drain_ms(ESP_AT_POST_ACK_DRAIN_MS);
	}
	return ok;
}

static int local_send_at_cmd_repeat(const char *cmd, const char *ack, uint32_t timeout_ms, unsigned max_try)
{
	unsigned a;

	for (a = 1U; a <= max_try; a++)
	{
		if (a > 1U)
		{
			if (local_wait_string(ack, ESP_AT_LATE_ACK_MS))
			{
				vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
				ctrl_preserve_uart_drain_ms(ESP_AT_POST_ACK_DRAIN_MS);
				return 1;
			}
			at_retry_backoff(a);
		}
		if (local_send_at_cmd(cmd, ack, timeout_ms))
			return 1;
	}
	return 0;
}

static void esp_read_cwjap_query(char *buf, size_t cap, uint32_t total_ms)
{
	size_t n = 0;
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(total_ms);

	if (!buf || cap < 4U)
		return;
	buf[0] = '\0';
	while (xTaskGetTickCount() < end && n + 1U < cap)
	{
		uint8_t c;

		if (!Esp8266_RecvByte(&c, 25U))
			continue;
		if (c == '\r')
			continue;
		buf[n++] = (char)c;
		buf[n] = '\0';
		if (n >= 3U && strstr(buf, "OK") != NULL && buf[n - 1] == '\n')
			break;
	}
}

static int wifi_already_on_ssid(void)
{
	char q[200];

	Esp8266_UartDrainMs(150U);
	USART3_SendStr("[ESP] >> AT+CWJAP?\r\n");
	Esp8266_SendStr("AT+CWJAP?\r\n");
	vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
	esp_read_cwjap_query(q, sizeof(q), 3000U);
	USART3_SendStr("[ESP] CWJAP? ");
	USART3_SendStr(q);
	USART3_SendStr("\r\n");
	if (strstr(q, "+CWJAP:") == NULL)
		return 0;
	if (strstr(q, ESP_WIFI_SSID) == NULL)
		return 0;
	return 1;
}

static void wifi_log_cwjap_fail(const char *cache)
{
	if (strstr(cache, "+CWJAP:1") != NULL)
		USART3_SendStr("[ESP] CWJAP fail: 1=no AP / SSID wrong or 5G-only\r\n");
	else if (strstr(cache, "+CWJAP:2") != NULL)
		USART3_SendStr("[ESP] CWJAP fail: 2=wrong password\r\n");
	else if (strstr(cache, "+CWJAP:3") != NULL)
		USART3_SendStr("[ESP] CWJAP fail: 3=assoc timeout\r\n");
	else if (strstr(cache, "+CWJAP:4") != NULL)
		USART3_SendStr("[ESP] CWJAP fail: 4=handshake fail\r\n");
}

static int wifi_wait_got_ip(uint32_t timeout_ms)
{
	uint8_t cache[512];
	size_t clen = 0;
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

	while (xTaskGetTickCount() < end)
	{
		uint8_t c;

		if (!Esp8266_RecvByte(&c, 35U))
			continue;
		if (clen + 1U < sizeof(cache))
		{
			cache[clen++] = c;
			cache[clen] = '\0';
		}
		else
		{
			memmove(cache, cache + 128U, clen - 128U);
			clen -= 128U;
			cache[clen++] = c;
			cache[clen] = '\0';
		}
		if (strstr((char *)cache, "+CWJAP:1") != NULL ||
		    strstr((char *)cache, "+CWJAP:2") != NULL ||
		    strstr((char *)cache, "+CWJAP:3") != NULL ||
		    strstr((char *)cache, "+CWJAP:4") != NULL)
		{
			wifi_log_cwjap_fail((char *)cache);
			return 0;
		}
		if (strstr((char *)cache, "\r\nERROR\r\n") != NULL ||
		    strstr((char *)cache, "\nERROR\n") != NULL)
		{
			USART3_SendStr("[ESP] ERR: AT ERROR during CWJAP\r\n");
			return 0;
		}
		if (strstr((char *)cache, "WIFI GOT IP") != NULL)
			return 1;
	}
	USART3_SendStr("[ESP] ERR: WIFI GOT IP timeout\r\n");
	return 0;
}

static void esp_log_sta_after_wifi(void)
{
	uint8_t buf[384];
	size_t n = 0;
	TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(2500U);

	Esp8266_UartDrainMs(80U);
	USART3_SendStr("[ESP] >> AT+CIFSR (STA IP)\r\n");
	Esp8266_SendStr("AT+CIFSR\r\n");
	vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
	while (xTaskGetTickCount() < end && n + 1U < sizeof(buf))
	{
		uint8_t c;

		if (!Esp8266_RecvByte(&c, 25U))
			continue;
		buf[n++] = c;
		buf[n] = '\0';
		if (n >= 4U && buf[n - 1] == '\n' && strstr((char *)buf, "OK") != NULL)
			break;
	}
	USART3_SendStr("[ESP] CIFSR: ");
	if (n > 0U)
		USART3_SendStr((char *)buf);
	else
		USART3_SendStr("(no data)");
	USART3_SendStr("\r\n");
	USART3_SendStr("[ESP] HINT: EMQX_MQTT_HOST=");
	USART3_SendStr(EMQX_MQTT_HOST);
	USART3_SendStr(" must be same subnet as STA\r\n");

#if ESP_DIAG_STEP_BY_STEP
	if (strstr((char *)buf, "192.168.137.") != NULL &&
	    strstr(EMQX_MQTT_HOST, "192.168.137.") == NULL &&
	    strstr(EMQX_MQTT_HOST, "10.") != NULL)
	{
		diag_fail("STA 192.168.137.x but EMQX host wrong subnet - fix EMQX_MQTT_HOST");
	}
#endif
}

static int local_mqtt_connect_flow(void)
{
	char cmd[256];
	char sub_rx[256];
	int already;

	s_ctrl_subscribed = 0;
	s_diag_stage = 3U;
	USART3_SendStr("[ESP] AT+MQTTCONN?\r\n");
	already = local_send_at_cmd("AT+MQTTCONN?", EMQX_MQTT_HOST, 2000U);
	if (!already)
	{
		USART3_SendStr("[ESP] MQTT connect: USERCFG + CONN\r\n");
		(void)snprintf(cmd, sizeof(cmd),
			       "AT+MQTTUSERCFG=%d,1,\"%s\",\"\",\"\",0,0,\"\"",
			       ESP8266_MQTT_LINK_ID, MQTT_CLIENT_ID);
		if (!local_send_at_cmd(cmd, "OK", 2000U))
		{
			USART3_SendStr("[ESP] ERR: AT+MQTTUSERCFG\r\n");
			return -1;
		}
		(void)snprintf(cmd, sizeof(cmd),
			       "AT+MQTTCONN=%d,\"%s\",%d,1",
			       ESP8266_MQTT_LINK_ID, EMQX_MQTT_HOST, EMQX_MQTT_PORT);
		if (!local_send_at_cmd_repeat(cmd, "OK", 10000U, ESP_AT_MQTTCONN_MAX))
		{
			USART3_SendStr("[ESP] ERR: AT+MQTTCONN\r\n");
			return -1;
		}
	}
	else
		USART3_SendStr("[ESP] MQTTCONN? already shows broker\r\n");

	if (MQTT_CTRL_TOPIC[0] != '\0')
	{
		s_diag_stage = 4U;
		(void)snprintf(cmd, sizeof(cmd),
			       "AT+MQTTSUB=%d,\"%s\",1",
			       ESP8266_MQTT_LINK_ID, MQTT_CTRL_TOPIC);
		if (!local_send_at_cmd_capture(cmd, "OK", 5000U, sub_rx, sizeof(sub_rx)))
		{
			USART3_SendStr("[ESP] ERR: AT+MQTTSUB fail\r\n");
			if (sub_rx[0] != '\0')
				esp_dump_rx_cache("[ESP] MQTTSUB raw RX:", (const uint8_t *)sub_rx, strlen(sub_rx));
#if ESP_DIAG_STEP_BY_STEP
			diag_fail("MQTTSUB failed - ctrl downlink unavailable");
#endif
			return -1;
		}
		else
		{
			s_ctrl_subscribed = 1;
			s_diag_stage = 5U;
			USART3_SendStr("[ESP] OK: MQTTSUB\r\n");
			if (sub_rx[0] != '\0')
				esp_dump_rx_cache("[ESP] MQTTSUB raw RX:", (const uint8_t *)sub_rx, strlen(sub_rx));
		}
	}
	else
	{
		s_diag_stage = 5U;
	}
	return 0;
}

int Emqx_InitBroker(void)
{
	char cw[160];
	unsigned wtry;
	enum { D_TOTAL = 9U };

	s_ready = 0;
	s_ctrl_subscribed = 0;
	s_diag_stage = 1U;
	USART3_SendStr("\r\n[ESP] --- Emqx_InitBroker ---\r\n");

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(1U, D_TOTAL, "USART3 debug link");
	diag_ok("USART3 prints OK");
#endif

	Esp8266_UartInit();
	Esp8266_UartDrainMs(800U);
	vTaskDelay(pdMS_TO_TICKS(300U));

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(2U, D_TOTAL, "USART1 init PA9=TX PA10=RX");
	diag_usart1_sr();
	diag_ok("GPIO AF + USART1 enabled");
#endif

#if ESP_DIAG_USART1_TX_PATTERN
	USART3_SendStr("[ESP] DIAG: USART1 PA9 tx 24x 0x55 (scope)\r\n");
	Esp8266_DebugTxPatternOnPa9();
	vTaskDelay(pdMS_TO_TICKS(100));
#endif

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(3U, D_TOTAL, "USART1 RX sniff (no AT TX)");
	diag_at_sniff(1200U);
	vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
	Esp8266_UartDrainMs(ESP_AT_POST_ACK_DRAIN_MS);
#endif

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(4U, D_TOTAL, "AT handshake retries");
#endif
	if (!local_send_at_cmd_repeat("AT", "OK", ESP_AT_FIRST_OK_MS, ESP_AT_HANDSHAKE_MAX))
	{
		USART3_SendStr("[ESP] HINT: no AT @115200 PA9->ESP RX PA10<-ESP TX GND 3V3 CH_PD high\r\n");
#if ESP_DIAG_STEP_BY_STEP
		diag_fail("STM32 <-> ESP8266 UART wiring/baud");
#endif
		return -1;
	}
#if ESP_DIAG_STEP_BY_STEP
	diag_ok("AT OK");
#endif

	if (!local_send_at_cmd_repeat("ATE0", "OK", 2000U, ESP_AT_SIMPLE_CMD_MAX))
		USART3_SendStr("[ESP] WARN: ATE0 fail (continue)\r\n");
	if (!local_send_at_cmd_repeat("AT+CWMODE=1", "OK", 2000U, ESP_AT_SIMPLE_CMD_MAX))
	{
#if ESP_DIAG_STEP_BY_STEP
		diag_fail("AT+CWMODE");
#endif
		return -1;
	}
	if (!local_send_at_cmd_repeat("AT+CIPMUX=0", "OK", 2000U, ESP_AT_SIMPLE_CMD_MAX))
	{
#if ESP_DIAG_STEP_BY_STEP
		diag_fail("AT+CIPMUX");
#endif
		return -1;
	}
#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(5U, D_TOTAL, "WiFi prep CWMODE CIPMUX");
	diag_ok("OK");
#endif

	USART3_SendStr("[ESP] target SSID=");
	USART3_SendStr(ESP_WIFI_SSID);
	USART3_SendStr("\r\n");
	s_diag_stage = 2U;

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(6U, D_TOTAL, "WiFi CWJAP or already on SSID");
#endif
	if (wifi_already_on_ssid())
	{
		USART3_SendStr("[ESP] OK: already on target SSID, skip CWJAP\r\n");
		vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
		Esp8266_UartDrainMs(ESP_AT_POST_ACK_DRAIN_MS);
	}
	else
	{
		(void)snprintf(cw, sizeof(cw), "AT+CWJAP=\"%s\",\"%s\"", ESP_WIFI_SSID, ESP_WIFI_PASS);
		for (wtry = 1U; wtry <= ESP_AT_CWJAP_MAX; wtry++)
		{
			if (wtry > 1U)
				at_retry_backoff(wtry);
			Esp8266_UartDrainMs(ESP_AT_PRE_CMD_DRAIN_MS);
			USART3_SendStr("[ESP] >> AT+CWJAP(...)\r\n");
			Esp8266_SendStr(cw);
			Esp8266_SendStr("\r\n");
			vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
			if (wifi_wait_got_ip(ESP_WIFI_GOT_IP_MS))
			{
				vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
				Esp8266_UartDrainMs(ESP_AT_POST_ACK_DRAIN_MS);
				break;
			}
			if (wtry >= ESP_AT_CWJAP_MAX)
			{
				USART3_SendStr("[ESP] HINT: esp_emqx_config.h SSID/pass; ESP only 2.4G\r\n");
#if ESP_DIAG_STEP_BY_STEP
				diag_fail("SSID/pass or 2.4G only or signal");
#endif
				return -1;
			}
		}
	}
#if ESP_DIAG_STEP_BY_STEP
	diag_ok("WiFi associated");
#endif

	Esp8266_UartDrainMs(200U);

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(7U, D_TOTAL, "STA IP CIFSR vs EMQX_MQTT_HOST subnet");
#endif
	esp_log_sta_after_wifi();

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(8U, D_TOTAL, "MQTT EMQX USERCFG MQTTCONN");
#endif
	if (local_mqtt_connect_flow() != 0)
	{
#if ESP_DIAG_STEP_BY_STEP
		diag_fail("broker IP:1883 EMQX running firewall MQTT AT firmware");
#endif
		return -1;
	}

	s_ready = 1;
	s_diag_stage = 5U;
	if (!s_announced_once)
	{
		/* 「网络连接成功」GB2312（network connected）：
		 *   网=CD F8  络=C2 E7  连=C1 AC  接=BD D3  成=B3 C9  功=B9 A6 */
		static const uint8_t k_net_ok[] = {
			0xCD, 0xF8,  0xC2, 0xE7,  0xC1, 0xAC,
			0xBD, 0xD3,  0xB3, 0xC9,  0xB9, 0xA6
		};
		(void)Tts_SpeakBytes(k_net_ok, sizeof(k_net_ok));
		s_announced_once = 1;
	}
	USART3_SendStr("[ESP] OK: EMQX ready client_id=");
	USART3_SendStr(MQTT_CLIENT_ID);
	USART3_SendStr(" topic=");
	USART3_SendStr(MQTT_PUBLISH_TOPIC);
	USART3_SendStr("\r\n");

#if ESP_DIAG_STEP_BY_STEP
	diag_hdr(9U, D_TOTAL, "Init done");
	diag_ok("subscribe MQTT_PUBLISH_TOPIC; set ESP_DIAG_STEP_BY_STEP=0 to quiet");
#endif
	return 0;
}

int Emqx_IsReady(void)
{
	return s_ready;
}

static int emqx_publish_json_topic(const char *topic, const char *json, const char *tag)
{
	char at_cmd[180];
	size_t json_len;
	unsigned ptry;

	if (!s_ready || !topic || !topic[0] || !json)
		return -1;
	json_len = strlen(json);
	if (json_len == 0U || json_len > 512U)
		return -1;

	(void)snprintf(at_cmd, sizeof(at_cmd),
		       "AT+MQTTPUBRAW=%d,\"%s\",%u,0,0",
		       ESP8266_MQTT_LINK_ID, topic, (unsigned)json_len);

	for (ptry = 1U; ptry <= ESP_AT_MQTTPUB_MAX; ptry++)
	{
		if (ptry > 1U)
			at_retry_backoff(ptry);
		/* Preserve async downlink bytes that may arrive right before a
		 * telemetry publish; otherwise ctrl frames are lost randomly. */
		ctrl_preserve_uart_drain_ms(ESP_AT_PRE_CMD_DRAIN_MS);
		USART3_SendStr("[ESP] >> ");
		USART3_SendStr(tag ? tag : "AT+MQTTPUBRAW");
		USART3_SendStr("\r\n");
		Esp8266_SendStr(at_cmd);
		Esp8266_SendStr("\r\n");
		vTaskDelay(pdMS_TO_TICKS(ESP_MQTT_CMD_POST_MS));
		if (!local_wait_string(">", 5000U))
		{
			USART3_SendStr("[ESP] ERR: no '>' for ");
			USART3_SendStr(tag ? tag : "publish");
			USART3_SendStr("\r\n");
#if ESP_DIAG_STEP_BY_STEP
			if (ptry == ESP_AT_MQTTPUB_MAX)
				diag_fail("MQTTPUBRAW no > prompt - MQTT lost");
#endif
			continue;
		}
		Esp8266_SendBytes((const uint8_t *)json, json_len);
		vTaskDelay(pdMS_TO_TICKS(ESP_AT_INTER_CMD_GAP_MS));
		if (local_wait_string("OK", 8000U))
		{
			USART3_SendStr("[ESP] ");
			USART3_SendStr(tag ? tag : "PUB");
			USART3_SendStr(" ok len=");
			{
				char n[16];
				(void)snprintf(n, sizeof(n), "%u", (unsigned)json_len);
				USART3_SendStr(n);
			}
			USART3_SendStr("\r\n");
			return 0;
		}
		USART3_SendStr("[ESP] ERR: ");
		USART3_SendStr(tag ? tag : "publish");
		USART3_SendStr(" no OK\r\n");
	}
	s_ready = 0;
	s_ctrl_subscribed = 0;
#if ESP_DIAG_STEP_BY_STEP
	diag_fail("publish failed - MQTT/EMQX");
#endif
	return -1;
}

int Emqx_PublishTelemetryJson(const char *json)
{
	return emqx_publish_json_topic(MQTT_PUBLISH_TOPIC, json, "PUB");
}

extern volatile float    g_cfg_temp_high_c;
extern volatile float    g_cfg_temp_recover_c;
extern volatile uint32_t g_cfg_temp_repeat_ms;
extern volatile uint32_t g_cfg_ir_repeat_ms;
extern volatile uint32_t g_cfg_ir_rest_after_ms;
extern volatile uint32_t g_cfg_ir_rest_repeat_ms;
extern volatile uint8_t  g_cfg_sg90_mode;
extern volatile uint8_t  g_cfg_sg90_idle_deg;
extern volatile uint8_t  g_cfg_sg90_alarm_deg;
extern volatile uint8_t  g_cfg_sg90_manual_deg;
extern volatile uint16_t g_cfg_hcsr04_near_cm;
extern volatile uint32_t g_cfg_near_repeat_ms;
extern volatile uint8_t  g_cfg_hw269_mode;
extern volatile uint8_t  g_cfg_hw269_level;
extern volatile uint8_t  g_cfg_tb6612_level;

static void ctrl_publish_apply_ack(unsigned applied)
{
	char ack[448];

	if (MQTT_CONFIG_ACK_TOPIC[0] == '\0' || applied == 0U)
		return;

	(void)snprintf(ack, sizeof(ack),
		       "{\"ok\":1,\"applied\":%u,\"ctrl_msg_count\":%u,"
		       "\"ctrl_apply_count\":%u,"
		       "\"temp_high_c\":%.1f,\"temp_recover_c\":%.1f,"
		       "\"temp_repeat_ms\":%lu,\"ir_repeat_ms\":%lu,"
		       "\"ir_rest_after_ms\":%lu,\"ir_rest_repeat_ms\":%lu,"
		       "\"sg90_mode\":%u,\"sg90_idle_deg\":%u,\"sg90_alarm_deg\":%u,"
		       "\"sg90_manual_deg\":%u,"
		       "\"hcsr04_near_cm\":%u,\"near_repeat_ms\":%lu,"
		       "\"hw269_mode\":%u,\"hw269_level\":%u,"
		       "\"tb6612_level\":%u}",
		       applied,
		       s_ctrl_msg_count,
		       s_ctrl_apply_count,
		       (double)g_cfg_temp_high_c,
		       (double)g_cfg_temp_recover_c,
		       (unsigned long)g_cfg_temp_repeat_ms,
		       (unsigned long)g_cfg_ir_repeat_ms,
		       (unsigned long)g_cfg_ir_rest_after_ms,
		       (unsigned long)g_cfg_ir_rest_repeat_ms,
		       (unsigned)g_cfg_sg90_mode,
		       (unsigned)g_cfg_sg90_idle_deg,
		       (unsigned)g_cfg_sg90_alarm_deg,
		       (unsigned)g_cfg_sg90_manual_deg,
		       (unsigned)g_cfg_hcsr04_near_cm,
		       (unsigned long)g_cfg_near_repeat_ms,
		       (unsigned)g_cfg_hw269_mode,
		       (unsigned)g_cfg_hw269_level,
		       (unsigned)g_cfg_tb6612_level);
	(void)emqx_publish_json_topic(MQTT_CONFIG_ACK_TOPIC, ack, "CFGACK");
}

/* ====================================================================
 *  MQTT downlink control command handling
 *  --------------------------------------------------------------------
 *  When ESP8266 receives a message on the subscribed topic it reports it
 *  back over USART1 in the form:
 *    +MQTTSUBRECV:<linkid>,"<topic>",<len>,<payload>\r\n
 *  We:
 *    1) Emqx_PollCtrlDownlink() accumulates RX bytes into s_ctrl_buf
 *       for at most max_ms.
 *    2) On seeing a complete +MQTTSUBRECV: line, take the declared <len>
 *       bytes of JSON payload.
 *    3) A minimalist JSON extractor pulls known keys out and writes them
 *       to the g_cfg_xxx globals in main.c.
 *  No JSON library is pulled in; sscanf / strstr is enough.
 * ==================================================================== */

extern volatile float    g_cfg_temp_high_c;
extern volatile float    g_cfg_temp_recover_c;
extern volatile uint32_t g_cfg_temp_repeat_ms;
extern volatile uint32_t g_cfg_ir_repeat_ms;
extern volatile uint32_t g_cfg_ir_rest_after_ms;
extern volatile uint32_t g_cfg_ir_rest_repeat_ms;
extern volatile uint8_t  g_cfg_sg90_mode;
extern volatile uint8_t  g_cfg_sg90_idle_deg;
extern volatile uint8_t  g_cfg_sg90_alarm_deg;
extern volatile uint8_t  g_cfg_sg90_manual_deg;
extern volatile uint16_t g_cfg_hcsr04_near_cm;
extern volatile uint32_t g_cfg_near_repeat_ms;
extern volatile uint8_t  g_cfg_hw269_mode;
extern volatile uint8_t  g_cfg_hw269_level;
extern volatile uint8_t  g_cfg_tb6612_level;

unsigned Emqx_CtrlMsgCount(void)   { return s_ctrl_msg_count; }
unsigned Emqx_CtrlApplyCount(void) { return s_ctrl_apply_count; }

/* Locate the start of the value for "key" inside a JSON payload: skips the
 * key name, the colon, and any whitespace. Returns NULL when not found.
 * Matches only within one contiguous payload string. */
static const char *json_find_value(const char *json, const char *key)
{
	char pattern[40];
	const char *p;

	(void)snprintf(pattern, sizeof(pattern), "\"%s\"", key);
	p = strstr(json, pattern);
	if (!p)
		return NULL;
	p += strlen(pattern);
	while (*p == ' ' || *p == '\t')
		p++;
	if (*p != ':')
		return NULL;
	p++;
	while (*p == ' ' || *p == '\t')
		p++;
	return p;
}

/* Apply a single +MQTTSUBRECV: payload onto the g_cfg_xxx globals.
 * Returns the number of fields that were successfully applied. */
static int ctrl_apply_json(const char *json)
{
	const char *v;
	int applied = 0;
	float    fv;
	uint32_t uv;
	int      iv;

	v = json_find_value(json, "temp_high_c");
	if (v && sscanf(v, "%f", &fv) == 1)
	{
		g_cfg_temp_high_c = fv;
		applied++;
	}
	v = json_find_value(json, "temp_recover_c");
	if (v && sscanf(v, "%f", &fv) == 1)
	{
		g_cfg_temp_recover_c = fv;
		applied++;
	}
	v = json_find_value(json, "temp_repeat_ms");
	if (v && sscanf(v, "%lu", (unsigned long *)&uv) == 1)
	{
		/* Match main.c cfg_temp_repeat_ms_safe(): 0 breaks timers; cap range. */
		if (uv == 0U)
			uv = 60000U;
		else if (uv < 1000U)
			uv = 1000U;
		else if (uv > 3600000UL)
			uv = 3600000UL;
		g_cfg_temp_repeat_ms = uv;
		applied++;
	}
	v = json_find_value(json, "ir_repeat_ms");
	if (v && sscanf(v, "%lu", (unsigned long *)&uv) == 1)
	{
		g_cfg_ir_repeat_ms = uv;
		applied++;
	}
	v = json_find_value(json, "ir_rest_after_ms");
	if (v && sscanf(v, "%lu", (unsigned long *)&uv) == 1)
	{
		g_cfg_ir_rest_after_ms = uv;
		applied++;
	}
	v = json_find_value(json, "ir_rest_repeat_ms");
	if (v && sscanf(v, "%lu", (unsigned long *)&uv) == 1)
	{
		g_cfg_ir_rest_repeat_ms = uv;
		applied++;
	}
	v = json_find_value(json, "sg90_mode");
	if (v && sscanf(v, "%d", &iv) == 1 && (iv == 0 || iv == 1))
	{
		g_cfg_sg90_mode = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "sg90_idle_deg");
	if (v && sscanf(v, "%d", &iv) == 1 && iv >= 0 && iv <= 180)
	{
		g_cfg_sg90_idle_deg = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "sg90_alarm_deg");
	if (v && sscanf(v, "%d", &iv) == 1 && iv >= 0 && iv <= 180)
	{
		g_cfg_sg90_alarm_deg = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "sg90_manual_deg");
	if (v && sscanf(v, "%d", &iv) == 1 && iv >= 0 && iv <= 180)
	{
		g_cfg_sg90_manual_deg = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "hcsr04_near_cm");
	if (v && sscanf(v, "%d", &iv) == 1 && iv >= 2 && iv <= 400)
	{
		g_cfg_hcsr04_near_cm = (uint16_t)iv;
		applied++;
	}
	v = json_find_value(json, "near_repeat_ms");
	if (v && sscanf(v, "%lu", (unsigned long *)&uv) == 1)
	{
		g_cfg_near_repeat_ms = uv;
		applied++;
	}
	v = json_find_value(json, "hw269_mode");
	if (v && sscanf(v, "%d", &iv) == 1 && (iv == 0 || iv == 1))
	{
		g_cfg_hw269_mode = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "hw269_level");
	if (v && sscanf(v, "%d", &iv) == 1 && iv >= 1 && iv <= 3)
	{
		g_cfg_hw269_level = (uint8_t)iv;
		applied++;
	}
	v = json_find_value(json, "tb6612_level");
	if (v)
	{
		const char *p = v;
		char *end = NULL;
		long lv;

		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '"')
			p++;
		lv = strtol(p, &end, 10);
		if (end != p && lv >= 0L && lv <= 3L)
		{
			g_cfg_tb6612_level = (uint8_t)lv;
			applied++;
		}
	}
	return applied;
}

/* Scan complete +MQTTSUBRECV: frames out of s_ctrl_buf and consume them.
 * After processing, returns the number of bytes still buffered (used to
 * decide whether to keep waiting for more data). */
static void ctrl_consume_buffer(void)
{
	for (;;)
	{
		char *head;
		char *payload;
		size_t payload_len;
		size_t consumed;
		int rc;

		head = strstr(s_ctrl_buf, "+MQTTSUBRECV:");
		if (!head)
		{
			/* No marker found. If the tail is close to overflowing,
			 * drop the first 256 bytes to make room for new data. */
			if (s_ctrl_len > sizeof(s_ctrl_buf) - 64U)
			{
				memmove(s_ctrl_buf, s_ctrl_buf + 256, s_ctrl_len - 256);
				s_ctrl_len -= 256;
				s_ctrl_buf[s_ctrl_len] = '\0';
			}
			return;
		}
		if (head != s_ctrl_buf)
		{
			s_ctrl_resync_count++;
			ctrl_drop_prefix((size_t)(head - s_ctrl_buf));
			head = s_ctrl_buf;
		}

		rc = ctrl_extract_payload_line(head, &payload, &payload_len, &consumed);
		if (rc == 0)
			return;
		if (rc < 0)
		{
			if (ctrl_resync_from(head, 192U))
				continue;
			return;
		}

		{
			char  saved   = payload[payload_len];
			int   applied;

			payload[payload_len] = '\0';
			USART3_SendStr("[CTRL] RX: ");
			USART3_SendStr(payload);
			USART3_SendStr("\r\n");
			applied = ctrl_apply_json(payload);
			payload[payload_len] = saved;

			s_ctrl_msg_count++;
			s_ctrl_apply_count += (unsigned)applied;
			ctrl_publish_apply_ack((unsigned)applied);
			USART3_SendStr("[CTRL] applied=");
			{
				char n[12];
				(void)snprintf(n, sizeof(n), "%d\r\n", applied);
				USART3_SendStr(n);
			}
		}

		/* Drop the consumed frame from the front of the buffer */
		ctrl_drop_prefix((size_t)((head - s_ctrl_buf) + consumed));
	}
}

int Emqx_PollCtrlDownlink(uint32_t max_ms)
{
	TickType_t end;
	int before;

	if (!s_ready)
		return 0;

	before = (int)s_ctrl_apply_count;
	ctrl_consume_buffer();	/* process any complete frame already buffered */
	end = xTaskGetTickCount() + pdMS_TO_TICKS(max_ms);
	while (xTaskGetTickCount() < end)
	{
		uint8_t c;
		if (!Esp8266_RecvByte(&c, 20U))
		{
			ctrl_consume_buffer();
			continue;
		}
		ctrl_append_rx_byte(c);
		ctrl_consume_buffer();
	}
	ctrl_consume_buffer();	/* final pass even if no new byte arrived */
	return (int)s_ctrl_apply_count - before;
}
