package com.example.shuzhuo

import android.content.Intent
import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import com.example.shuzhuo.auth.LoginActivity
import com.example.shuzhuo.auth.UserStore
import com.example.shuzhuo.ui.HomeActivity

/**
 * Tiny launcher activity that dispatches to either the login screen or the
 * home screen depending on whether someone is already logged in locally.
 *
 * We do not host any UI here so the activity finishes immediately after
 * starting whichever target activity is appropriate.
 */
class MainActivity : AppCompatActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val target = if (UserStore.currentUser(this) != null) {
            HomeActivity::class.java
        } else {
            LoginActivity::class.java
        }
        startActivity(Intent(this, target))
        finish()
    }
}
