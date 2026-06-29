package com.example.shuzhuo.flask

import com.google.gson.annotations.SerializedName

data class ApiEnvelope<T>(
    val code: Int,
    val message: String,
    val data: T?,
)

/** Matches GET /api/health `data` object from flask_server.py. */
data class HealthPayload(
    val service: String,
    val db: String,
    val time: String,
)

data class LoginRequest(
    val username: String,
    val password: String,
)

data class RegisterRequest(
    val username: String,
    val password: String,
    @SerializedName("display_name") val displayName: String,
)

data class ServerUser(
    val id: Int,
    val username: String,
    @SerializedName("display_name") val displayName: String?,
    val role: String,
    @SerializedName("is_active") val isActive: Boolean,
    @SerializedName("last_login_at") val lastLoginAt: String?,
    @SerializedName("created_at") val createdAt: String,
)

data class TelemetryUploadRequest(
    @SerializedName("device_id") val deviceId: String,
    @SerializedName("reported_at") val reportedAt: String,
    @SerializedName("dht_ok") val dhtOk: Boolean,
    @SerializedName("temp_c") val tempC: Double?,
    @SerializedName("rh_pct") val rhPct: Double?,
    @SerializedName("ldr_raw") val ldrRaw: Int,
    @SerializedName("ldr_pct_inv") val ldrPctInv: Int,
    @SerializedName("dist_cm") val distCm: Int,
    @SerializedName("dist_ok") val distOk: Boolean,
    @SerializedName("ir_beam") val irBeam: Boolean,
    @SerializedName("srv_deg") val servoDeg: Int,
)

data class TelemetryHistoryItem(
    val id: Long,
    @SerializedName("device_id") val deviceId: String,
    @SerializedName("reported_at") val reportedAt: String,
    @SerializedName("temp_c") val tempC: Double?,
    @SerializedName("rh_pct") val rhPct: Double?,
    @SerializedName("ldr_pct_inv") val ldrPctInv: Int?,
    @SerializedName("dist_cm") val distCm: Int?,
    @SerializedName("dist_ok") val distOk: Boolean,
    @SerializedName("ir_beam") val irBeam: Boolean,
    @SerializedName("srv_deg") val servoDeg: Int?,
)

/** One continuous IR-beam-blocked interval from GET /api/telemetry/ir_blocked_sessions */
data class IrBlockedSessionItem(
    @SerializedName("started_at") val startedAt: String,
    @SerializedName("ended_at") val endedAt: String?,
    @SerializedName("duration_ms") val durationMs: Long,
    val ongoing: Boolean,
    @SerializedName("sample_count") val sampleCount: Int,
    @SerializedName("temp_avg_c") val tempAvgC: Double?,
    @SerializedName("temp_max_c") val tempMaxC: Double?,
    @SerializedName("rh_avg_pct") val rhAvgPct: Double?,
    @SerializedName("dist_min_cm") val distMinCm: Int?,
    @SerializedName("dist_max_cm") val distMaxCm: Int?,
    @SerializedName("servo_deg_last") val servoDegLast: Int?,
)

data class ThresholdHistoryItem(
    val id: Long,
    @SerializedName("device_id") val deviceId: String,
    @SerializedName("operator_name") val operatorName: String?,
    @SerializedName("temp_high_c") val tempHighC: Float?,
    @SerializedName("temp_recover_c") val tempRecoverC: Float?,
    @SerializedName("temp_repeat_ms") val tempRepeatMs: Long?,
    @SerializedName("ir_repeat_ms") val irRepeatMs: Long?,
    @SerializedName("ir_rest_after_ms") val irRestAfterMs: Long?,
    @SerializedName("ir_rest_repeat_ms") val irRestRepeatMs: Long?,
    @SerializedName("sg90_idle_deg") val sg90IdleDeg: Int?,
    @SerializedName("sg90_alarm_deg") val sg90AlarmDeg: Int?,
    @SerializedName("hcsr04_near_cm") val hcsr04NearCm: Int?,
    @SerializedName("near_repeat_ms") val nearRepeatMs: Long?,
    val note: String?,
    @SerializedName("created_at") val createdAt: String,
)

data class ThresholdSaveRequest(
    @SerializedName("device_id") val deviceId: String,
    @SerializedName("operator_name") val operatorName: String?,
    @SerializedName("temp_high_c") val tempHighC: Float,
    @SerializedName("temp_recover_c") val tempRecoverC: Float,
    @SerializedName("temp_repeat_ms") val tempRepeatMs: Long,
    @SerializedName("ir_repeat_ms") val irRepeatMs: Long,
    @SerializedName("ir_rest_after_ms") val irRestAfterMs: Long,
    @SerializedName("ir_rest_repeat_ms") val irRestRepeatMs: Long,
    @SerializedName("sg90_idle_deg") val sg90IdleDeg: Int,
    @SerializedName("sg90_alarm_deg") val sg90AlarmDeg: Int,
    @SerializedName("hcsr04_near_cm") val hcsr04NearCm: Int,
    @SerializedName("near_repeat_ms") val nearRepeatMs: Long,
    val note: String?,
)

data class OperationLogItem(
    val id: Long,
    val username: String?,
    @SerializedName("device_id") val deviceId: String?,
    val action: String,
    val detail: String?,
    val source: String,
    @SerializedName("created_at") val createdAt: String,
)

data class LogRequest(
    val action: String,
    val username: String?,
    @SerializedName("device_id") val deviceId: String?,
    val detail: String?,
    val source: String = "android",
)
