package com.example.shuzhuo.ui.settings

import android.content.Intent
import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Toast
import androidx.fragment.app.Fragment
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.auth.LoginActivity
import com.example.shuzhuo.auth.UserStore
import com.example.shuzhuo.data.BrokerSettings
import com.example.shuzhuo.data.FlaskSettings
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.databinding.FragmentSettingsBinding
import com.example.shuzhuo.flask.FlaskApiClient
import com.example.shuzhuo.flask.FlaskRepository
import com.example.shuzhuo.flask.OperationLogItem
import com.example.shuzhuo.mqtt.MqttManager
import com.example.shuzhuo.util.BeijingTime
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

class SettingsFragment : Fragment() {

    private var _binding: FragmentSettingsBinding? = null
    private val binding get() = _binding!!

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        _binding = FragmentSettingsBinding.inflate(inflater, container, false)
        return binding.root
    }

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        loadInto(SettingsStore.load(requireContext()), SettingsStore.loadFlask(requireContext()))

        binding.btnSave.setOnClickListener { onSave() }
        binding.btnResetDefaults.setOnClickListener { onResetDefaults() }
        binding.btnLogout.setOnClickListener { onLogout() }
        binding.btnTestFlask.setOnClickListener { onTestFlask() }

        val user = UserStore.currentUser(requireContext())
        binding.tvLoggedAs.text = getString(
            R.string.set_logged_in_as,
            user?.displayName ?: user?.username ?: "-",
        )
        viewLifecycleOwner.lifecycleScope.launch { loadLogs() }
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }

    private fun loadInto(broker: BrokerSettings, flask: FlaskSettings) {
        binding.etHost.setText(broker.host)
        binding.etPort.setText(broker.port.toString())
        binding.etClientId.setText(broker.clientId)
        binding.etUser.setText(broker.username)
        binding.etPass.setText(broker.password)
        binding.etTopicTele.setText(broker.telemetryTopic)
        binding.etTopicCtrl.setText(broker.ctrlTopic)
        binding.etApiBaseUrl.setText(flask.baseUrl)
        binding.etDeviceId.setText(flask.deviceId)
    }

    private fun onTestFlask() {
        val draft = binding.etApiBaseUrl.text?.toString()?.trim().orEmpty()
        if (draft.isEmpty()) {
            toastShort(R.string.msg_empty_fields)
            return
        }
        val appContext = requireContext().applicationContext
        viewLifecycleOwner.lifecycleScope.launch {
            try {
                val h = FlaskRepository.pingFlask(appContext, draft)
                toastLong(getString(R.string.toast_flask_ping_ok, "${h.service} · ${h.db}"))
            } catch (e: CancellationException) {
                throw e
            } catch (e: Throwable) {
                toastLong(getString(R.string.toast_flask_ping_fail, e.message ?: "error"))
            }
        }
    }

    private fun onSave() {
        binding.root.clearFocus()
        val (brokerSettings, flaskSettings) = binding.readValidatedSettings()
            ?: run {
                toastShort(R.string.msg_empty_fields)
                return
            }

        SettingsStore.saveFlask(requireContext(), flaskSettings)
        FlaskApiClient.invalidate()
        MqttManager.reconnectWith(requireContext().applicationContext, brokerSettings)

        val appContext = requireContext().applicationContext
        val username = UserStore.currentUser(requireContext())?.username
        viewLifecycleOwner.lifecycleScope.launch {
            try {
                FlaskRepository.logAction(
                    context = appContext,
                    action = "settings_save",
                    username = username,
                    detail = "mqtt=${brokerSettings.host}:${brokerSettings.port}, flask=${SettingsStore.normalizeBaseUrl(flaskSettings.baseUrl)}",
                )
                loadLogs()
            } catch (e: CancellationException) {
                throw e
            } catch (_: Throwable) {
                // Offline Flask should not break the screen.
            }
        }
        toastShort(R.string.set_saved)
        loadInto(SettingsStore.load(requireContext()), SettingsStore.loadFlask(requireContext()))
    }

    private fun onResetDefaults() {
        loadInto(
            BrokerSettings(
                host = SettingsStore.DEFAULT_HOST,
                port = SettingsStore.DEFAULT_PORT,
                username = "",
                password = "",
                clientId = SettingsStore.defaultClientId(),
                telemetryTopic = SettingsStore.DEFAULT_TELEMETRY_TOPIC,
                ctrlTopic = SettingsStore.DEFAULT_CTRL_TOPIC,
            ),
            FlaskSettings(
                baseUrl = SettingsStore.DEFAULT_API_BASE_URL,
                deviceId = SettingsStore.DEFAULT_DEVICE_ID,
            ),
        )
    }

    private fun onLogout() {
        UserStore.logout(requireContext())
        MqttManager.disconnect()
        startActivity(
            Intent(requireContext(), LoginActivity::class.java)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK),
        )
        requireActivity().finish()
    }

    private suspend fun loadLogs() {
        val b = _binding ?: return
        val appContext = context?.applicationContext ?: return
        b.tvRecentLogs.setText(R.string.logs_loading)
        val items = try {
            FlaskRepository.fetchLogs(appContext)
        } catch (e: CancellationException) {
            throw e
        } catch (_: Throwable) {
            emptyList()
        }
        val out = _binding ?: return
        out.tvRecentLogs.text = when {
            items.isEmpty() -> getString(R.string.logs_empty)
            else -> items.joinToString("\n\n") { it.asSummary() }
        }
    }

    private fun OperationLogItem.asSummary(): String =
        "${BeijingTime.formatIsoUtcToBeijing(createdAt)}  $action\n${detail ?: source}"

    private fun toastShort(resId: Int) =
        Toast.makeText(requireContext(), resId, Toast.LENGTH_SHORT).show()

    private fun toastLong(text: String) =
        Toast.makeText(requireContext(), text, Toast.LENGTH_LONG).show()
}

private fun FragmentSettingsBinding.readValidatedSettings(): Pair<BrokerSettings, FlaskSettings>? {
    val host = etHost.text?.toString()?.trim().orEmpty()
    val port = etPort.text?.toString()?.trim()?.toIntOrNull() ?: return null
    if (host.isEmpty() || port !in 1..65535) return null

    val apiBaseUrl = etApiBaseUrl.text?.toString()?.trim().orEmpty()
    val deviceId = etDeviceId.text?.toString()?.trim().orEmpty()
    if (apiBaseUrl.isEmpty() || deviceId.isEmpty()) return null

    val broker = BrokerSettings(
        host = host,
        port = port,
        username = etUser.text?.toString().orEmpty(),
        password = etPass.text?.toString().orEmpty(),
        clientId = etClientId.text?.toString().orEmpty()
            .ifBlank { SettingsStore.defaultClientId() },
        telemetryTopic = etTopicTele.text?.toString()?.trim().orEmpty()
            .ifBlank { SettingsStore.DEFAULT_TELEMETRY_TOPIC },
        ctrlTopic = etTopicCtrl.text?.toString()?.trim().orEmpty()
            .ifBlank { SettingsStore.DEFAULT_CTRL_TOPIC },
    )
    return broker to FlaskSettings(baseUrl = apiBaseUrl, deviceId = deviceId)
}
