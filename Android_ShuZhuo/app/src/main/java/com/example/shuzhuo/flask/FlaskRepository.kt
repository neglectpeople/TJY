package com.example.shuzhuo.flask

import android.content.Context
import com.example.shuzhuo.auth.SessionUser
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.data.Telemetry
import com.example.shuzhuo.data.Thresholds
import org.json.JSONObject
import java.time.Instant
import retrofit2.HttpException

object FlaskRepository {

    /**
     * Quick reachability check using the address typed in settings (no need to save first).
     * @throws IllegalStateException same wrapping as other API calls on failure
     */
    suspend fun pingFlask(context: Context, baseUrlDraft: String): HealthPayload {
        val envelope = apiCall {
            FlaskApiClient.serviceForBaseUrl(baseUrlDraft).health()
        }
        return envelope.requireData()
    }

    suspend fun login(context: Context, username: String, password: String): SessionUser {
        val envelope = apiCall {
            FlaskApiClient.service(context).login(
                LoginRequest(username = username.trim(), password = password),
            )
        }
        val user = envelope.requireData()
        return user.toSessionUser()
    }

    suspend fun register(
        context: Context,
        username: String,
        password: String,
        displayName: String = username,
    ): SessionUser {
        val envelope = apiCall {
            FlaskApiClient.service(context).register(
                RegisterRequest(
                    username = username.trim(),
                    password = password,
                    displayName = displayName.trim().ifBlank { username.trim() },
                )
            )
        }
        val user = envelope.requireData()
        return user.toSessionUser()
    }

    suspend fun uploadTelemetry(context: Context, telemetry: Telemetry) {
        val flask = SettingsStore.loadFlask(context)
        apiCall {
            FlaskApiClient.service(context).uploadTelemetry(
                TelemetryUploadRequest(
                    deviceId = flask.deviceId,
                    reportedAt = Instant.ofEpochMilli(telemetry.receivedAtMs).toString(),
                    dhtOk = telemetry.dhtOk,
                    tempC = telemetry.tempC,
                    rhPct = telemetry.rhPct,
                    ldrRaw = telemetry.ldrRaw,
                    ldrPctInv = telemetry.ldrPctInverted,
                    distCm = telemetry.distCm,
                    distOk = telemetry.distOk,
                    irBeam = telemetry.irBeamClear,
                    servoDeg = telemetry.servoDeg,
                )
            )
        }.requireOk()
    }

    suspend fun fetchTelemetryHistory(context: Context, limit: Int = 6): List<TelemetryHistoryItem> {
        val flask = SettingsStore.loadFlask(context)
        return apiCall {
            FlaskApiClient.service(context).getTelemetryHistory(flask.deviceId, limit)
        }
            .requireDataList()
    }

    suspend fun fetchIrBlockedSessions(
        context: Context,
        hours: Int,
        limit: Int = 1200,
    ): List<IrBlockedSessionItem> {
        val flask = SettingsStore.loadFlask(context)
        return apiCall {
            FlaskApiClient.service(context).getIrBlockedSessions(flask.deviceId, hours, limit)
        }
            .requireDataList()
    }

    suspend fun fetchLatestThresholds(context: Context): Thresholds? {
        val flask = SettingsStore.loadFlask(context)
        val envelope = apiCall {
            FlaskApiClient.service(context).getLatestThresholds(flask.deviceId)
        }
        val data = envelope.requireNullableData()
        return data?.toThresholds()
    }

    suspend fun saveThresholds(
        context: Context,
        thresholds: Thresholds,
        operatorName: String?,
        note: String? = null,
    ) {
        val flask = SettingsStore.loadFlask(context)
        apiCall {
            FlaskApiClient.service(context).saveThresholds(
                ThresholdSaveRequest(
                    deviceId = flask.deviceId,
                    operatorName = operatorName,
                    tempHighC = thresholds.tempHighC,
                    tempRecoverC = thresholds.tempRecoverC,
                    tempRepeatMs = thresholds.tempRepeatMs,
                    irRepeatMs = thresholds.irRepeatMs,
                    irRestAfterMs = thresholds.irRestAfterMs,
                    irRestRepeatMs = thresholds.irRestRepeatMs,
                    sg90IdleDeg = thresholds.sg90IdleDeg,
                    sg90AlarmDeg = thresholds.sg90AlarmDeg,
                    hcsr04NearCm = thresholds.hcsr04NearCm,
                    nearRepeatMs = thresholds.nearRepeatMs,
                    note = note,
                )
            )
        }.requireOk()
    }

    suspend fun fetchThresholdHistory(context: Context, limit: Int = 6): List<ThresholdHistoryItem> {
        val flask = SettingsStore.loadFlask(context)
        return apiCall {
            FlaskApiClient.service(context).getThresholdHistory(flask.deviceId, limit)
        }
            .requireDataList()
    }

    suspend fun logAction(
        context: Context,
        action: String,
        username: String? = null,
        detail: String? = null,
    ) {
        val flask = SettingsStore.loadFlask(context)
        apiCall {
            FlaskApiClient.service(context).createLog(
                LogRequest(
                    action = action,
                    username = username,
                    deviceId = flask.deviceId,
                    detail = detail,
                )
            )
        }.requireOk()
    }

    suspend fun fetchLogs(context: Context, limit: Int = 10): List<OperationLogItem> {
        val flask = SettingsStore.loadFlask(context)
        return apiCall {
            FlaskApiClient.service(context).getLogs(limit = limit, deviceId = flask.deviceId)
        }
            .requireDataList()
    }

    private suspend fun <T> apiCall(block: suspend () -> T): T = try {
        block()
    } catch (e: HttpException) {
        val body = e.response()?.errorBody()?.string().orEmpty()
        val message = extractServerMessage(body)
        throw IllegalStateException(message.ifBlank { "http_${e.code()}" })
    } catch (e: Exception) {
        throw IllegalStateException(e.message ?: "network_unreachable")
    }

    private fun extractServerMessage(body: String): String {
        if (body.isBlank()) return ""
        return runCatching {
            JSONObject(body).optString("message")
        }.getOrDefault("")
    }

    private fun ApiEnvelope<*>.requireOk() {
        if (code != 0) {
            throw IllegalStateException(message.ifBlank { "server error" })
        }
    }

    private fun <T> ApiEnvelope<T>.requireData(): T {
        if (code != 0 || data == null) {
            throw IllegalStateException(message.ifBlank { "server error" })
        }
        return data
    }

    private fun <T> ApiEnvelope<T?>.requireNullableData(): T? {
        if (code != 0) {
            throw IllegalStateException(message.ifBlank { "server error" })
        }
        return data
    }

    private fun <T> ApiEnvelope<List<T>>.requireDataList(): List<T> {
        if (code != 0) {
            throw IllegalStateException(message.ifBlank { "server error" })
        }
        return data.orEmpty()
    }

    private fun ServerUser.toSessionUser(): SessionUser = SessionUser(
        id = id,
        username = username,
        displayName = displayName,
        role = role,
    )

    private fun ThresholdHistoryItem.toThresholds(): Thresholds = Thresholds(
        tempHighC = tempHighC ?: Thresholds().tempHighC,
        tempRecoverC = tempRecoverC ?: Thresholds().tempRecoverC,
        tempRepeatMs = tempRepeatMs ?: Thresholds().tempRepeatMs,
        irRepeatMs = irRepeatMs ?: Thresholds().irRepeatMs,
        irRestAfterMs = irRestAfterMs ?: Thresholds().irRestAfterMs,
        irRestRepeatMs = irRestRepeatMs ?: Thresholds().irRestRepeatMs,
        sg90IdleDeg = sg90IdleDeg ?: Thresholds().sg90IdleDeg,
        sg90AlarmDeg = sg90AlarmDeg ?: Thresholds().sg90AlarmDeg,
        hcsr04NearCm = hcsr04NearCm ?: Thresholds().hcsr04NearCm,
        nearRepeatMs = nearRepeatMs ?: Thresholds().nearRepeatMs,
    )
}
