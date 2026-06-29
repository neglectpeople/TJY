package com.example.shuzhuo.auth

import android.content.Context
import com.example.shuzhuo.data.AppPrefs

/**
 * Stores the current signed-in user locally after Flask auth succeeds.
 * Credentials are never persisted on the device; only the small session
 * snapshot needed by the UI is cached.
 */
data class SessionUser(
    val id: Int,
    val username: String,
    val displayName: String?,
    val role: String,
)

object UserStore {

    private const val KEY_CURRENT_ID = "current_user_id"
    private const val KEY_CURRENT_USERNAME = "current_user_username"
    private const val KEY_CURRENT_DISPLAY_NAME = "current_user_display_name"
    private const val KEY_CURRENT_ROLE = "current_user_role"

    fun saveCurrentUser(context: Context, user: SessionUser) {
        AppPrefs.get(context).edit().apply {
            putInt(KEY_CURRENT_ID, user.id)
            putString(KEY_CURRENT_USERNAME, user.username)
            putString(KEY_CURRENT_DISPLAY_NAME, user.displayName)
            putString(KEY_CURRENT_ROLE, user.role)
            apply()
        }
    }

    fun currentUser(context: Context): SessionUser? {
        val sp = AppPrefs.get(context)
        val username = sp.getString(KEY_CURRENT_USERNAME, null) ?: return null
        return SessionUser(
            id = sp.getInt(KEY_CURRENT_ID, -1),
            username = username,
            displayName = sp.getString(KEY_CURRENT_DISPLAY_NAME, null),
            role = sp.getString(KEY_CURRENT_ROLE, "user") ?: "user",
        )
    }

    fun logout(context: Context) {
        AppPrefs.get(context).edit().apply {
            remove(KEY_CURRENT_ID)
            remove(KEY_CURRENT_USERNAME)
            remove(KEY_CURRENT_DISPLAY_NAME)
            remove(KEY_CURRENT_ROLE)
            apply()
        }
    }
}
