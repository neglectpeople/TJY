package com.example.shuzhuo.mqtt

import android.content.Context
import androidx.lifecycle.LiveData
import androidx.lifecycle.MutableLiveData
import com.example.shuzhuo.data.BrokerSettings
import com.example.shuzhuo.data.ConfigAck
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.data.Telemetry
import org.eclipse.paho.client.mqttv3.IMqttActionListener
import org.eclipse.paho.client.mqttv3.IMqttDeliveryToken
import org.eclipse.paho.client.mqttv3.IMqttToken
import org.eclipse.paho.client.mqttv3.MqttAsyncClient
import org.eclipse.paho.client.mqttv3.MqttCallbackExtended
import org.eclipse.paho.client.mqttv3.MqttConnectOptions
import org.eclipse.paho.client.mqttv3.MqttMessage
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Single shared MQTT client for the whole app. Talks to the F103 firmware
 * via the EMQX broker.
 *
 * Connection state, latest telemetry, and last ack are exposed as LiveData
 * so fragments can observe them without bothering with threading.
 */
object MqttManager {

    enum class State { DISCONNECTED, CONNECTING, CONNECTED, ERROR }

    data class LogEntry(val timeMs: Long, val text: String)

    private const val MAX_LOG = 80

    private var client: MqttAsyncClient? = null
    private var settings: BrokerSettings? = null
    private val isConnectingOrConnected = AtomicBoolean(false)

    private val _state = MutableLiveData(State.DISCONNECTED)
    val state: LiveData<State> = _state

    private val _telemetry = MutableLiveData<Telemetry?>(null)
    val telemetry: LiveData<Telemetry?> = _telemetry

    private val _configAck = MutableLiveData<ConfigAck?>(null)
    val configAck: LiveData<ConfigAck?> = _configAck

    private val _lastError = MutableLiveData<String?>(null)
    val lastError: LiveData<String?> = _lastError

    private val _log = MutableLiveData<List<LogEntry>>(emptyList())
    val log: LiveData<List<LogEntry>> = _log

    /** True if the client is in CONNECTED state. */
    fun isConnected(): Boolean = _state.value == State.CONNECTED

    @Synchronized
    fun ensureConnected(context: Context) {
        if (isConnectingOrConnected.get()) return
        val s = SettingsStore.load(context)
        connectInternal(s)
    }

    @Synchronized
    fun reconnectWith(context: Context, newSettings: BrokerSettings) {
        SettingsStore.save(context, newSettings)
        disconnectInternal()
        connectInternal(newSettings)
    }

    @Synchronized
    fun disconnect() {
        disconnectInternal()
    }

    /**
     * Publish [payload] to the configured control topic (downlink to F103).
     * Returns true if the publish was queued, false if not connected.
     */
    fun publishCtrl(payload: String): Boolean {
        val c = client ?: return false
        val s = settings ?: return false
        if (!c.isConnected) return false
        return try {
            val msg = MqttMessage(payload.toByteArray(Charsets.UTF_8))
            msg.qos = 1
            msg.isRetained = false
            c.publish(s.ctrlTopic, msg)
            appendLog("publish -> ${s.ctrlTopic}: $payload")
            true
        } catch (t: Throwable) {
            _lastError.postValue("publish failed: ${t.message}")
            appendLog("publish error: ${t.message}")
            false
        }
    }

    private fun connectInternal(s: BrokerSettings) {
        settings = s
        isConnectingOrConnected.set(true)
        _state.postValue(State.CONNECTING)
        appendLog("connecting to tcp://${s.host}:${s.port} as ${s.clientId}")

        val serverUri = "tcp://${s.host}:${s.port}"
        val cli = try {
            MqttAsyncClient(serverUri, s.clientId, MemoryPersistence())
        } catch (t: Throwable) {
            isConnectingOrConnected.set(false)
            _state.postValue(State.ERROR)
            _lastError.postValue("invalid broker URI: ${t.message}")
            appendLog("client create failed: ${t.message}")
            return
        }
        client = cli

        cli.setCallback(object : MqttCallbackExtended {
            override fun connectComplete(reconnect: Boolean, serverURI: String?) {
                _state.postValue(State.CONNECTED)
                appendLog(if (reconnect) "reconnected to $serverURI" else "connected to $serverURI")
                subscribeTopic(s.telemetryTopic)
                subscribeTopic(SettingsStore.configAckTopic(s.ctrlTopic))
            }

            override fun connectionLost(cause: Throwable?) {
                _state.postValue(State.DISCONNECTED)
                _lastError.postValue("connection lost: ${cause?.message ?: "unknown"}")
                appendLog("connection lost: ${cause?.message ?: "unknown"}")
            }

            override fun messageArrived(topic: String?, message: MqttMessage?) {
                val payload = message?.payload?.toString(Charsets.UTF_8) ?: return
                if (topic == s.telemetryTopic) {
                    Telemetry.fromJson(payload)?.let { _telemetry.postValue(it) }
                } else if (topic == SettingsStore.configAckTopic(s.ctrlTopic)) {
                    ConfigAck.fromJson(payload)?.let { _configAck.postValue(it) }
                }
                appendLog("recv $topic: ${payload.take(120)}")
            }

            override fun deliveryComplete(token: IMqttDeliveryToken?) {
                // no-op; publish() is QoS1 and we don't need ack callbacks for the UI
            }
        })

        val opts = MqttConnectOptions().apply {
            isAutomaticReconnect = true
            isCleanSession = true
            connectionTimeout = 10
            keepAliveInterval = 30
            if (s.username.isNotBlank()) {
                userName = s.username
                if (s.password.isNotEmpty()) password = s.password.toCharArray()
            }
        }

        try {
            cli.connect(opts, null, object : IMqttActionListener {
                override fun onSuccess(asyncActionToken: IMqttToken?) {
                    // connectComplete callback handles the success state
                }

                override fun onFailure(asyncActionToken: IMqttToken?, exception: Throwable?) {
                    isConnectingOrConnected.set(false)
                    _state.postValue(State.ERROR)
                    val msg = exception?.message ?: "unknown error"
                    _lastError.postValue("connect failed: $msg")
                    appendLog("connect failed: $msg")
                }
            })
        } catch (t: Throwable) {
            isConnectingOrConnected.set(false)
            _state.postValue(State.ERROR)
            _lastError.postValue("connect threw: ${t.message}")
            appendLog("connect threw: ${t.message}")
        }
    }

    private fun subscribeTopic(topic: String) {
        val cli = client ?: return
        try {
            cli.subscribe(topic, 0, null, object : IMqttActionListener {
                override fun onSuccess(asyncActionToken: IMqttToken?) {
                    appendLog("subscribed: $topic")
                }

                override fun onFailure(asyncActionToken: IMqttToken?, exception: Throwable?) {
                    appendLog("subscribe failed [$topic]: ${exception?.message}")
                    _lastError.postValue("subscribe failed [$topic]: ${exception?.message}")
                }
            })
        } catch (t: Throwable) {
            appendLog("subscribe threw [$topic]: ${t.message}")
        }
    }

    private fun disconnectInternal() {
        val c = client
        client = null
        isConnectingOrConnected.set(false)
        if (c != null) {
            try {
                if (c.isConnected) c.disconnect()
                c.close()
            } catch (_: Throwable) {
                // ignore: we're tearing down regardless
            }
        }
        _state.postValue(State.DISCONNECTED)
        appendLog("disconnected")
    }

    private fun appendLog(text: String) {
        val current = _log.value.orEmpty()
        val next = (current + LogEntry(System.currentTimeMillis(), text)).takeLast(MAX_LOG)
        _log.postValue(next)
    }
}
