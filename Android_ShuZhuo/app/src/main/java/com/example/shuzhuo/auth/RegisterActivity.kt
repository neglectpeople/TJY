package com.example.shuzhuo.auth

import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.databinding.ActivityRegisterBinding
import com.example.shuzhuo.flask.FlaskRepository
import kotlinx.coroutines.launch

class RegisterActivity : AppCompatActivity() {

    private lateinit var binding: ActivityRegisterBinding

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityRegisterBinding.inflate(layoutInflater)
        setContentView(binding.root)

        binding.etFlaskBaseUrl.setText(SettingsStore.loadFlask(this).baseUrl)

        binding.btnRegister.setOnClickListener {
            lifecycleScope.launch { attemptRegister() }
        }
        binding.btnBackToLogin.setOnClickListener { finish() }
    }

    private suspend fun attemptRegister() {
        val flaskUrl = binding.etFlaskBaseUrl.text?.toString()?.trim().orEmpty()
        if (flaskUrl.isEmpty()) {
            toastRes(R.string.msg_empty_fields)
            return
        }
        persistFlaskBaseUrlDraft(flaskUrl)

        val u = binding.etUsername.text?.toString().orEmpty().trim()
        val p1 = binding.etPassword.text?.toString().orEmpty()
        val p2 = binding.etPasswordConfirm.text?.toString().orEmpty()

        if (u.isEmpty() || p1.isEmpty()) {
            toastRes(R.string.msg_empty_fields)
            return
        }
        if (p1 != p2) {
            toastRes(R.string.msg_password_mismatch)
            return
        }
        binding.btnRegister.isEnabled = false
        try {
            FlaskRepository.register(applicationContext, u, p1)
            toastRes(R.string.msg_register_ok)
            finish()
        } catch (t: Throwable) {
            toastShort(mapRegisterServerMessage(t.message))
        } finally {
            binding.btnRegister.isEnabled = true
        }
    }
}
