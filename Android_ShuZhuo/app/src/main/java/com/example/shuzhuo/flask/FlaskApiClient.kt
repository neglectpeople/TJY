package com.example.shuzhuo.flask

import android.content.Context
import com.example.shuzhuo.data.SettingsStore
import okhttp3.OkHttpClient
import okhttp3.logging.HttpLoggingInterceptor
import retrofit2.Retrofit
import retrofit2.converter.gson.GsonConverterFactory
import java.util.concurrent.TimeUnit

object FlaskApiClient {

    private var cachedBaseUrl: String? = null
    private var cachedService: FlaskApiService? = null

    private val httpClient by lazy {
        val logger = HttpLoggingInterceptor().apply {
            level = HttpLoggingInterceptor.Level.BODY
        }
        OkHttpClient.Builder()
            .connectTimeout(10, TimeUnit.SECONDS)
            .readTimeout(15, TimeUnit.SECONDS)
            .writeTimeout(15, TimeUnit.SECONDS)
            .addInterceptor(logger)
            .build()
    }

    @Synchronized
    fun service(context: Context): FlaskApiService {
        val baseUrl = SettingsStore.loadFlask(context).baseUrl
        val cached = cachedService
        if (cached != null && cachedBaseUrl == baseUrl) {
            return cached
        }
        val service = newRetrofit(baseUrl).create(FlaskApiService::class.java)
        cachedBaseUrl = baseUrl
        cachedService = service
        return service
    }

    /**
     * One-off API for the URL currently in the settings field (not cached with [service]).
     */
    fun serviceForBaseUrl(baseUrlDraft: String): FlaskApiService {
        val baseUrl = SettingsStore.normalizeBaseUrl(baseUrlDraft)
        return newRetrofit(baseUrl).create(FlaskApiService::class.java)
    }

    private fun newRetrofit(baseUrl: String): Retrofit =
        Retrofit.Builder()
            .baseUrl(baseUrl)
            .client(httpClient)
            .addConverterFactory(GsonConverterFactory.create())
            .build()

    @Synchronized
    fun invalidate() {
        cachedBaseUrl = null
        cachedService = null
    }
}
