package com.example.shuzhuo.data

import android.content.Context
import android.content.SharedPreferences

/**
 * Single SharedPreferences file backing everything (auth + broker settings).
 * Kept intentionally simple; no encryption, this is a LAN-only demo app.
 */
internal object AppPrefs {

    private const val FILE_NAME = "shuzhuo_prefs"

    fun get(context: Context): SharedPreferences =
        context.applicationContext.getSharedPreferences(FILE_NAME, Context.MODE_PRIVATE)
}
