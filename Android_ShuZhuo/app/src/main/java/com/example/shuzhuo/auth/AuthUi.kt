package com.example.shuzhuo.auth

import android.content.Context
import android.widget.Toast
import com.example.shuzhuo.R
import com.example.shuzhuo.data.FlaskSettings
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.flask.FlaskApiClient

fun Context.persistFlaskBaseUrlDraft(url: String) {
    val cur = SettingsStore.loadFlask(this)
    SettingsStore.saveFlask(this, FlaskSettings(baseUrl = url.trim(), deviceId = cur.deviceId))
    FlaskApiClient.invalidate()
}

fun Context.toastRes(resId: Int) =
    Toast.makeText(this, resId, Toast.LENGTH_SHORT).show()

fun Context.toastShort(msg: String) =
    Toast.makeText(this, msg, Toast.LENGTH_SHORT).show()

fun Context.toastLong(msg: String) =
    Toast.makeText(this, msg, Toast.LENGTH_LONG).show()

fun Context.mapRegisterServerMessage(message: String?): String {
    val msg = message.orEmpty()
    return when {
        msg.contains("username already exists", ignoreCase = true) -> getString(R.string.msg_register_taken)
        msg.contains("missing field", ignoreCase = true) -> getString(R.string.msg_empty_fields)
        msg.contains("username must be at least 3", ignoreCase = true) -> getString(R.string.msg_username_too_short)
        msg.contains("password must be at least 6", ignoreCase = true) -> getString(R.string.msg_password_too_short)
        msg.isBlank() -> getString(R.string.msg_server_unreachable)
        else -> getString(R.string.msg_server_unreachable)
    }
}

fun Context.mapLoginServerMessage(message: String?): String {
    val msg = message.orEmpty()
    return when {
        msg.contains("invalid username or password", ignoreCase = true) -> getString(R.string.msg_login_failed)
        msg.contains("missing field", ignoreCase = true) -> getString(R.string.msg_empty_fields)
        msg.contains("username must be at least 3", ignoreCase = true) -> getString(R.string.msg_username_too_short)
        msg.contains("password must be at least 6", ignoreCase = true) -> getString(R.string.msg_password_too_short)
        msg.isBlank() -> getString(R.string.msg_server_unreachable)
        else -> getString(R.string.msg_server_unreachable)
    }
}
