package com.example.shuzhuo.auth

import android.content.Intent
import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.databinding.ActivityLoginBinding
import com.example.shuzhuo.flask.FlaskRepository
import com.example.shuzhuo.ui.HomeActivity
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

class LoginActivity : AppCompatActivity() {

    private lateinit var binding: ActivityLoginBinding

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityLoginBinding.inflate(layoutInflater)
        setContentView(binding.root)

        binding.etFlaskBaseUrl.setText(SettingsStore.loadFlask(this).baseUrl)

        binding.btnLogin.setOnClickListener {
            lifecycleScope.launch { attemptLogin() }
        }
        binding.btnGoRegister.setOnClickListener {
            startActivity(Intent(this, RegisterActivity::class.java))
        }
        binding.btnLoginTestFlask.setOnClickListener {
            val draft = binding.etFlaskBaseUrl.text?.toString()?.trim().orEmpty()
            if (draft.isEmpty()) {
                toastRes(R.string.msg_empty_fields)
                return@setOnClickListener
            }
            lifecycleScope.launch {
                try {
                    val h = FlaskRepository.pingFlask(applicationContext, draft)
                    toastLong(getString(R.string.toast_flask_ping_ok, "${h.service} · ${h.db}"))
                } catch (e: CancellationException) {
                    throw e
                } catch (e: Throwable) {
                    toastLong(getString(R.string.toast_flask_ping_fail, e.message ?: "error"))
                }
            }
        }
    }

    private suspend fun attemptLogin() {
        val flaskUrl = binding.etFlaskBaseUrl.text?.toString()?.trim().orEmpty()
        if (flaskUrl.isEmpty()) {
            toastRes(R.string.msg_empty_fields)
            return
        }
        persistFlaskBaseUrlDraft(flaskUrl)

        val u = binding.etUsername.text?.toString().orEmpty().trim()
        val p = binding.etPassword.text?.toString().orEmpty()
        if (u.isEmpty() || p.isEmpty()) {
            toastRes(R.string.msg_empty_fields)
            return
        }
        binding.btnLogin.isEnabled = false
        try {
            val user = FlaskRepository.login(applicationContext, u, p)
            UserStore.saveCurrentUser(this, user)
            startActivity(Intent(this, HomeActivity::class.java))
            finish()
        } catch (t: Throwable) {
            toastLong(mapLoginServerMessage(t.message))
        } finally {
            binding.btnLogin.isEnabled = true
        }
    }
}
