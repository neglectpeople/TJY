package com.example.shuzhuo.ui

import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.fragment.app.Fragment
import com.example.shuzhuo.R
import com.example.shuzhuo.databinding.ActivityHomeBinding
import com.example.shuzhuo.mqtt.MqttManager
import com.example.shuzhuo.ui.dashboard.DashboardFragment
import com.example.shuzhuo.ui.desk.DeskUsageFragment
import com.example.shuzhuo.ui.settings.SettingsFragment
import com.example.shuzhuo.ui.thresholds.ThresholdsFragment

class HomeActivity : AppCompatActivity() {

    private lateinit var binding: ActivityHomeBinding

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityHomeBinding.inflate(layoutInflater)
        setContentView(binding.root)

        binding.bottomNav.setOnItemSelectedListener { item ->
            when (item.itemId) {
                R.id.nav_dashboard -> showFragment(DashboardFragment(), getString(R.string.tab_dashboard))
                R.id.nav_desk -> showFragment(DeskUsageFragment(), getString(R.string.desk_usage_title))
                R.id.nav_thresholds -> showFragment(ThresholdsFragment(), getString(R.string.tab_thresholds))
                R.id.nav_settings -> showFragment(SettingsFragment(), getString(R.string.tab_settings))
                else -> false
            }
        }

        if (savedInstanceState == null) {
            binding.bottomNav.selectedItemId = R.id.nav_dashboard
        }

        MqttManager.state.observe(this) { renderConnState(it) }

        // Start (or resume) MQTT as soon as the user is on the home screen.
        MqttManager.ensureConnected(applicationContext)
    }

    private fun showFragment(fragment: Fragment, title: String): Boolean {
        binding.tvTitle.text = title
        supportFragmentManager.beginTransaction()
            .replace(binding.fragmentHost.id, fragment)
            .commit()
        return true
    }

    private fun renderConnState(state: MqttManager.State?) {
        val (label, colorRes) = when (state) {
            MqttManager.State.CONNECTED   -> R.string.conn_connected to R.color.ok_green
            MqttManager.State.CONNECTING  -> R.string.conn_connecting to R.color.warn_amber
            MqttManager.State.ERROR       -> R.string.conn_error to R.color.error_red
            else                          -> R.string.conn_disconnected to R.color.text_muted
        }
        binding.tvConnState.setText(label)
        val color = ContextCompat.getColor(this, colorRes)
        binding.connDot.background.setTint(color)
    }
}
