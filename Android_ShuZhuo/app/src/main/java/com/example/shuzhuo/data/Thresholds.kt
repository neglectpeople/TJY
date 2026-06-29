package com.example.shuzhuo.data

import org.json.JSONObject

/**
 * Mirrors the runtime-modifiable thresholds in F103 main.c (the g_cfg_xxx
 * volatile globals). All fields are optional in the wire format: only the
 * keys whose value differs from the device's current state need to be sent.
 *
 * See Hardware/esp_emqx.h and User/main.c for the source-of-truth.
 */
data class Thresholds(
    val tempHighC: Float = 35.0f,
    val tempRecoverC: Float = 33.0f,
    val tempRepeatMs: Long = 60_000L,
    val irRepeatMs: Long = 3_000L,
    val irRestAfterMs: Long = 5_000L,
    val irRestRepeatMs: Long = 10_000L,
    val sg90IdleDeg: Int = 90,
    val sg90AlarmDeg: Int = 0,
    val hcsr04NearCm: Int = 60,
    val nearRepeatMs: Long = 5_000L,
) {

    /** Build the JSON payload to send to MQTT_CTRL_TOPIC. */
    fun toJson(): String = JSONObject().apply {
        put("temp_high_c", tempHighC.toDouble())
        put("temp_recover_c", tempRecoverC.toDouble())
        put("temp_repeat_ms", tempRepeatMs)
        put("ir_repeat_ms", irRepeatMs)
        put("ir_rest_after_ms", irRestAfterMs)
        put("ir_rest_repeat_ms", irRestRepeatMs)
        put("sg90_idle_deg", sg90IdleDeg)
        put("sg90_alarm_deg", sg90AlarmDeg)
        put("hcsr04_near_cm", hcsr04NearCm)
        put("near_repeat_ms", nearRepeatMs)
    }.toString()

    companion object {
        const val PREFS_KEY = "thresholds_last_sent"

        /** Build a JSON payload containing only the keys that changed vs. [previous]. */
        fun diffJson(previous: Thresholds, next: Thresholds): String? {
            val obj = JSONObject()
            if (previous.tempHighC != next.tempHighC) obj.put("temp_high_c", next.tempHighC.toDouble())
            if (previous.tempRecoverC != next.tempRecoverC) obj.put("temp_recover_c", next.tempRecoverC.toDouble())
            if (previous.tempRepeatMs != next.tempRepeatMs) obj.put("temp_repeat_ms", next.tempRepeatMs)
            if (previous.irRepeatMs != next.irRepeatMs) obj.put("ir_repeat_ms", next.irRepeatMs)
            if (previous.irRestAfterMs != next.irRestAfterMs) obj.put("ir_rest_after_ms", next.irRestAfterMs)
            if (previous.irRestRepeatMs != next.irRestRepeatMs) obj.put("ir_rest_repeat_ms", next.irRestRepeatMs)
            if (previous.sg90IdleDeg != next.sg90IdleDeg) obj.put("sg90_idle_deg", next.sg90IdleDeg)
            if (previous.sg90AlarmDeg != next.sg90AlarmDeg) obj.put("sg90_alarm_deg", next.sg90AlarmDeg)
            if (previous.hcsr04NearCm != next.hcsr04NearCm) obj.put("hcsr04_near_cm", next.hcsr04NearCm)
            if (previous.nearRepeatMs != next.nearRepeatMs) obj.put("near_repeat_ms", next.nearRepeatMs)
            return if (obj.length() == 0) null else obj.toString()
        }
    }
}
