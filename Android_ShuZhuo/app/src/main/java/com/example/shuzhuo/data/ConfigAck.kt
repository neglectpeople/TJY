package com.example.shuzhuo.data

import org.json.JSONObject

data class ConfigAck(
    val ok: Boolean,
    val applied: Int,
    val ctrlMsgCount: Int,
    val ctrlApplyCount: Int,
    val thresholds: Thresholds,
    val receivedAtMs: Long,
) {
    companion object {
        fun fromJson(payload: String, receivedAtMs: Long = System.currentTimeMillis()): ConfigAck? =
            runCatching {
                val obj = JSONObject(payload)
                ConfigAck(
                    ok = obj.optInt("ok", 0) == 1,
                    applied = obj.optInt("applied", 0),
                    ctrlMsgCount = obj.optInt("ctrl_msg_count", 0),
                    ctrlApplyCount = obj.optInt("ctrl_apply_count", 0),
                    thresholds = Thresholds(
                        tempHighC = obj.optDouble("temp_high_c", Thresholds().tempHighC.toDouble()).toFloat(),
                        tempRecoverC = obj.optDouble("temp_recover_c", Thresholds().tempRecoverC.toDouble()).toFloat(),
                        tempRepeatMs = obj.optLong("temp_repeat_ms", Thresholds().tempRepeatMs),
                        irRepeatMs = obj.optLong("ir_repeat_ms", Thresholds().irRepeatMs),
                        irRestAfterMs = obj.optLong("ir_rest_after_ms", Thresholds().irRestAfterMs),
                        irRestRepeatMs = obj.optLong("ir_rest_repeat_ms", Thresholds().irRestRepeatMs),
                        sg90IdleDeg = obj.optInt("sg90_idle_deg", Thresholds().sg90IdleDeg),
                        sg90AlarmDeg = obj.optInt("sg90_alarm_deg", Thresholds().sg90AlarmDeg),
                        hcsr04NearCm = obj.optInt("hcsr04_near_cm", Thresholds().hcsr04NearCm),
                        nearRepeatMs = obj.optLong("near_repeat_ms", Thresholds().nearRepeatMs),
                    ),
                    receivedAtMs = receivedAtMs,
                )
            }.getOrNull()
    }
}
