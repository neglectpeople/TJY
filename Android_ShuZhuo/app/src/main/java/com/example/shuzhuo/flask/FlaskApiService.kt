package com.example.shuzhuo.flask

import retrofit2.http.Body
import retrofit2.http.GET
import retrofit2.http.POST
import retrofit2.http.Query

interface FlaskApiService {

    @GET("api/health")
    suspend fun health(): ApiEnvelope<HealthPayload>

    @POST("api/auth/login")
    suspend fun login(@Body body: LoginRequest): ApiEnvelope<ServerUser>

    @POST("api/auth/register")
    suspend fun register(@Body body: RegisterRequest): ApiEnvelope<ServerUser>

    @POST("api/telemetry")
    suspend fun uploadTelemetry(@Body body: TelemetryUploadRequest): ApiEnvelope<TelemetryHistoryItem>

    @GET("api/telemetry/latest")
    suspend fun getTelemetryHistory(
        @Query("device_id") deviceId: String,
        @Query("limit") limit: Int,
    ): ApiEnvelope<List<TelemetryHistoryItem>>

    @GET("api/telemetry/ir_blocked_sessions")
    suspend fun getIrBlockedSessions(
        @Query("device_id") deviceId: String,
        @Query("hours") hours: Int,
        @Query("limit") limit: Int,
    ): ApiEnvelope<List<IrBlockedSessionItem>>

    @POST("api/thresholds")
    suspend fun saveThresholds(@Body body: ThresholdSaveRequest): ApiEnvelope<ThresholdHistoryItem>

    @GET("api/thresholds/latest")
    suspend fun getLatestThresholds(
        @Query("device_id") deviceId: String,
    ): ApiEnvelope<ThresholdHistoryItem?>

    @GET("api/thresholds/history")
    suspend fun getThresholdHistory(
        @Query("device_id") deviceId: String,
        @Query("limit") limit: Int,
    ): ApiEnvelope<List<ThresholdHistoryItem>>

    @POST("api/logs")
    suspend fun createLog(@Body body: LogRequest): ApiEnvelope<OperationLogItem>

    @GET("api/logs")
    suspend fun getLogs(
        @Query("limit") limit: Int,
        @Query("device_id") deviceId: String? = null,
        @Query("username") username: String? = null,
        @Query("action") action: String? = null,
    ): ApiEnvelope<List<OperationLogItem>>
}
