package com.example.shuzhuo.data

import android.content.Context

/**
 * MQTT broker connection settings, persisted locally.
 *
 * The defaults match esp_emqx_config.h on the F103 firmware so that a fresh
 * install can talk to the device without manual configuration in the lab.
 */
data class BrokerSettings(
    val host: String,
    val port: Int,
    val username: String,
    val password: String,
    val clientId: String,
    val telemetryTopic: String,
    val ctrlTopic: String,
)

data class FlaskSettings(
    val baseUrl: String,
    val deviceId: String,
)

object SettingsStore {

    private const val KEY_HOST = "broker_host"
    private const val KEY_PORT = "broker_port"
    private const val KEY_USER = "broker_user"
    private const val KEY_PASS = "broker_pass"
    private const val KEY_CLIENT_ID = "broker_client_id"
    private const val KEY_TELE_TOPIC = "topic_telemetry"
    private const val KEY_CTRL_TOPIC = "topic_ctrl"
    private const val KEY_API_BASE_URL = "api_base_url"
    private const val KEY_DEVICE_ID = "device_id"

    const val DEFAULT_HOST = "10.16.30.94"
    const val DEFAULT_PORT = 1883
    const val DEFAULT_CLIENT_ID_PREFIX = "android-"
    const val DEFAULT_TELEMETRY_TOPIC = "/device/f103/telemetry"
    const val DEFAULT_CTRL_TOPIC = "/device/f103/ctrl"
    const val DEFAULT_CONFIG_ACK_TOPIC = "/device/f103/config_ack"
    const val DEFAULT_API_BASE_URL = "http://10.16.30.94:5000/"
    const val DEFAULT_DEVICE_ID = "f103"

    fun load(context: Context): BrokerSettings {
        val sp = AppPrefs.get(context)
        return BrokerSettings(
            host = sp.getString(KEY_HOST, DEFAULT_HOST) ?: DEFAULT_HOST,
            port = sp.getInt(KEY_PORT, DEFAULT_PORT),
            username = sp.getString(KEY_USER, "") ?: "",
            password = sp.getString(KEY_PASS, "") ?: "",
            clientId = sp.getString(KEY_CLIENT_ID, defaultClientId()) ?: defaultClientId(),
            telemetryTopic = sp.getString(KEY_TELE_TOPIC, DEFAULT_TELEMETRY_TOPIC)
                ?: DEFAULT_TELEMETRY_TOPIC,
            ctrlTopic = sp.getString(KEY_CTRL_TOPIC, DEFAULT_CTRL_TOPIC) ?: DEFAULT_CTRL_TOPIC,
        )
    }

    fun save(context: Context, settings: BrokerSettings) {
        AppPrefs.get(context).edit().run {
            putString(KEY_HOST, settings.host.trim())
            putInt(KEY_PORT, settings.port)
            putString(KEY_USER, settings.username)
            putString(KEY_PASS, settings.password)
            putString(
                KEY_CLIENT_ID,
                settings.clientId.ifBlank { defaultClientId() }.take(64),
            )
            putString(KEY_TELE_TOPIC, settings.telemetryTopic.trim())
            putString(KEY_CTRL_TOPIC, settings.ctrlTopic.trim())
            commit()
        }
    }

    fun loadFlask(context: Context): FlaskSettings {
        val sp = AppPrefs.get(context)
        return FlaskSettings(
            baseUrl = normalizeBaseUrl(
                sp.getString(KEY_API_BASE_URL, DEFAULT_API_BASE_URL) ?: DEFAULT_API_BASE_URL,
            ),
            deviceId = sp.getString(KEY_DEVICE_ID, DEFAULT_DEVICE_ID)?.trim()
                ?.ifBlank { DEFAULT_DEVICE_ID }
                ?: DEFAULT_DEVICE_ID,
        )
    }

    fun saveFlask(context: Context, settings: FlaskSettings) {
        AppPrefs.get(context).edit().run {
            putString(KEY_API_BASE_URL, normalizeBaseUrl(settings.baseUrl))
            putString(KEY_DEVICE_ID, settings.deviceId.trim().ifBlank { DEFAULT_DEVICE_ID })
            commit()
        }
    }

    fun defaultClientId(): String =
        DEFAULT_CLIENT_ID_PREFIX + (System.currentTimeMillis() and 0xFFFFFF).toString(16)

    fun configAckTopic(ctrlTopic: String): String {
        val trimmed = ctrlTopic.trim().ifBlank { DEFAULT_CTRL_TOPIC }
        return when {
            trimmed == DEFAULT_CTRL_TOPIC -> DEFAULT_CONFIG_ACK_TOPIC
            trimmed.endsWith("/ctrl") -> trimmed.removeSuffix("/ctrl") + "/config_ack"
            else -> "$trimmed/ack"
        }
    }

    fun normalizeBaseUrl(url: String): String {
        val trimmed = url.trim().ifBlank { DEFAULT_API_BASE_URL }
        val withScheme = if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) {
            trimmed
        } else {
            "http://$trimmed"
        }
        return if (withScheme.endsWith("/")) withScheme else "$withScheme/"
    }
}
