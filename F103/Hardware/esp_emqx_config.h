#ifndef ESP_EMQX_CONFIG_H
#define ESP_EMQX_CONFIG_H

/*
 * 可在 Keil「Options for Target → C/C++ → Define」里宏定义，或在本文件直接改默认值。
 * EMQX 默认端口 1883。**EMQX_MQTT_HOST 必须与 ESP 的 STA IP 同网段**（路由器里能看到 ESP 的 IP）。
 * Windows「移动热点」下 STA 常为 **192.168.137.x**，开热点的电脑多为 **192.168.137.1**。
 * 若 ipconfig 里热点适配器是 **10.16.x.x** 且 ESP 也是 10.16.x.x，才把 EMQX 设为对应 IPv4。
 * 切勿：ESP 在 192.168.137.x 却把 Broker 写成 10.16.x.x（跨网段，MQTT 连不上）。
 * ESP8266 需固件支持 **MQTT AT**（AT+MQTTUSERCFG / AT+MQTTCONN / AT+MQTTPUBRAW）；
 * WiFi 仍为 AT+CWJAP。ESP8266 **仅 2.4G**，连 5G-only 路由会失败；SSID 区分大小写。
 */
#ifndef ESP_WIFI_SSID
#define ESP_WIFI_SSID		"FALLEN_LEAVES"
#endif
#ifndef ESP_WIFI_PASS
#define ESP_WIFI_PASS		"4u4u4u4u"
#endif
#ifndef EMQX_MQTT_HOST
/* 与 STA 192.168.137.x 同网段的 Windows 热点主机（常为 .1）；若环境为 10.16 段则改为 ipconfig 中的 IPv4 */
#define EMQX_MQTT_HOST		"10.16.30.94"
#endif
#ifndef EMQX_MQTT_PORT
#define EMQX_MQTT_PORT		1883
#endif
#ifndef MQTT_CLIENT_ID
/* 勿与电脑 MQTTX 等重复，否则 Broker 可能踢掉一方 */
#define MQTT_CLIENT_ID		"f103"
#endif
#ifndef MQTT_PUBLISH_TOPIC
#define MQTT_PUBLISH_TOPIC	"/device/f103/telemetry"
#endif
/* MQTT 下行遥控 topic。Android 等把 JSON 命令发到这里即可在线改阈值。
 * 留空（""）则不订阅。 */
#ifndef MQTT_CTRL_TOPIC
#define MQTT_CTRL_TOPIC		"/device/f103/ctrl"
#endif
#ifndef MQTT_CONFIG_ACK_TOPIC
#define MQTT_CONFIG_ACK_TOPIC	"/device/f103/config_ack"
#endif
#ifndef ESP_WIFI_GOT_IP_MS
#define ESP_WIFI_GOT_IP_MS		45000U
#endif
/* 发 AT 后延时再开始等应答；过小易出现「OK 未到已开始判超时」或与人工/串口助手时序不一致 */
#ifndef ESP_MQTT_CMD_POST_MS
#define ESP_MQTT_CMD_POST_MS		200U
#endif
/*
 * 发 AT 前排空 RX：**人手/串口助手模拟 ESP 时不要过大**：否则会把你刚发出来的迟到 OK 当成垃圾丢掉。
 * 默认 0；线上噪声大时可改为 30～60。
 */
#ifndef ESP_AT_PRE_CMD_DRAIN_MS
#define ESP_AT_PRE_CMD_DRAIN_MS		0U
#endif
/* 某条指令已判超时后，重发前再等的「迟到应答」窗口（毫秒），避免 OK 刚抵达就被 drain/下一条 AT 顶掉 */
#ifndef ESP_AT_LATE_ACK_MS
#define ESP_AT_LATE_ACK_MS		1500U
#endif
/* 已匹配到应答后再延时（毫秒），再执行下一条指令；缓解 AT 过密导致漏收 OK */
#ifndef ESP_AT_INTER_CMD_GAP_MS
#define ESP_AT_INTER_CMD_GAP_MS		150U
#endif
/* 匹配应答后再短时排空尾部 \\r\\n 等 */
#ifndef ESP_AT_POST_ACK_DRAIN_MS
#define ESP_AT_POST_ACK_DRAIN_MS	80U
#endif
/* 首条 AT 握手等单条 OK（毫秒）。人工/串口助手模拟建议 >=10000，且须在收到 AT 之后再发 OK\r\n */
#ifndef ESP_AT_FIRST_OK_MS
#define ESP_AT_FIRST_OK_MS		6000U
#endif
/* 1=在 Emqx_InitBroker 里经 USART1/PA9 发测试字节，示波器可看到 TX 有活动 */
#ifndef ESP_DIAG_USART1_TX_PATTERN
#define ESP_DIAG_USART1_TX_PATTERN	1
#endif
/*
 * 1=USART3 打印 [ESP-D] STEP 1/9 … 9/9，逐项定位。
 *   1 调试头  2 USART1  3 单发AT+RX十六进制  4 AT握手  5 CWMODE/CIPMUX
 *   6 WiFi    7 CIFSR与Broker网段  8 MQTT连EMQX  9 完成
 * 量产或日志过多时改为 0。
 * STEP3 仅做 USART1 RX 监听（不发 AT），第一条 AT 在 STEP4 握手发出，避免重复发 AT / 误判噪声里的 ok 片段。
 */
#ifndef ESP_DIAG_STEP_BY_STEP
#define ESP_DIAG_STEP_BY_STEP		1
#endif

/* AT 超时重试：握手与每条指令可单独配置次数与间隔（毫秒） */
#ifndef ESP_AT_RETRY_GAP_MS
#define ESP_AT_RETRY_GAP_MS		700
#endif
#ifndef ESP_AT_HANDSHAKE_MAX
#define ESP_AT_HANDSHAKE_MAX		5
#endif
#ifndef ESP_AT_SIMPLE_CMD_MAX
#define ESP_AT_SIMPLE_CMD_MAX		4
#endif
#ifndef ESP_AT_CWJAP_MAX
#define ESP_AT_CWJAP_MAX		5
#endif
#ifndef ESP_AT_MQTTCONN_MAX
#define ESP_AT_MQTTCONN_MAX		4
#endif
#ifndef ESP_AT_MQTTPUB_MAX
#define ESP_AT_MQTTPUB_MAX		3
#endif

#endif
