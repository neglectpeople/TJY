package com.example.shuzhuo.ui.dashboard

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Toast
import androidx.fragment.app.Fragment
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.data.Telemetry
import com.example.shuzhuo.databinding.FragmentDashboardBinding
import com.example.shuzhuo.databinding.ItemMetricCardBinding
import com.example.shuzhuo.flask.FlaskRepository
import com.example.shuzhuo.flask.TelemetryHistoryItem
import com.example.shuzhuo.mqtt.MqttManager
import com.example.shuzhuo.util.BeijingTime
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch
import org.json.JSONObject

/**
 * Real-time telemetry dashboard. All six fields published by the F103
 * firmware are shown as small "metric cards" that update whenever a new
 * payload arrives on the configured telemetry topic.
 */
class DashboardFragment : Fragment() {

    private var _binding: FragmentDashboardBinding? = null
    private val binding get() = _binding!!

    private lateinit var temp: ItemMetricCardBinding
    private lateinit var humidity: ItemMetricCardBinding
    private lateinit var light: ItemMetricCardBinding
    private lateinit var distance: ItemMetricCardBinding
    private lateinit var ir: ItemMetricCardBinding
    private lateinit var servo: ItemMetricCardBinding

    private var lastUploadedAtMs: Long = -1L

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        _binding = FragmentDashboardBinding.inflate(inflater, container, false)

        temp = ItemMetricCardBinding.bind(binding.cardTemp.root)
        humidity = ItemMetricCardBinding.bind(binding.cardHumidity.root)
        light = ItemMetricCardBinding.bind(binding.cardLight.root)
        distance = ItemMetricCardBinding.bind(binding.cardDistance.root)
        ir = ItemMetricCardBinding.bind(binding.cardIr.root)
        servo = ItemMetricCardBinding.bind(binding.cardServo.root)

        initCards()
        return binding.root
    }

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        viewLifecycleOwner.lifecycleScope.launch { loadHistory() }
        bindServoControls()
        bindLedControls()
        bindFanControls()
        MqttManager.telemetry.observe(viewLifecycleOwner) { t ->
            if (t == null) {
                binding.tvLastUpdate.setText(R.string.dashboard_no_data)
                binding.tvServoStatus.setText(R.string.dashboard_servo_status_unknown)
                binding.tvLedStatus.setText(R.string.dashboard_led_status_unknown)
                binding.tvFanStatus.setText(R.string.dashboard_fan_status_unknown)
            } else {
                render(t)
                maybeUpload(t)
            }
        }
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }

    private fun initCards() {
        temp.tvCardLabel.setText(R.string.card_temperature)
        temp.tvCardUnit.setText(R.string.unit_celsius)

        humidity.tvCardLabel.setText(R.string.card_humidity)
        humidity.tvCardUnit.setText(R.string.unit_percent)

        light.tvCardLabel.setText(R.string.card_light)
        light.tvCardUnit.setText(R.string.unit_percent)

        distance.tvCardLabel.setText(R.string.card_distance)
        distance.tvCardUnit.setText(R.string.unit_cm)

        ir.tvCardLabel.setText(R.string.card_ir)
        ir.tvCardUnit.text = ""

        servo.tvCardLabel.setText(R.string.card_servo)
        servo.tvCardUnit.setText(R.string.unit_deg)

        listOf(temp, humidity, light, distance, ir, servo).forEach {
            it.tvCardValue.setText(R.string.value_unknown)
        }
    }

    private fun render(t: Telemetry) {
        binding.tvLastUpdate.text = getString(
            R.string.dashboard_last_update,
            BeijingTime.formatClock(t.receivedAtMs),
        )

        temp.tvCardValue.text = t.tempC?.let { "%.1f".format(it) } ?: getString(R.string.value_unknown)
        humidity.tvCardValue.text = t.rhPct?.let { "%.1f".format(it) } ?: getString(R.string.value_unknown)
        light.tvCardValue.text = t.ldrPctInverted.toString()
        distance.tvCardValue.text = if (t.distOk) t.distCm.toString() else getString(R.string.value_unknown)
        ir.tvCardValue.setText(if (t.irBeamClear) R.string.ir_clear else R.string.ir_blocked)
        servo.tvCardValue.text = t.servoDeg.toString()
        renderServoStatus(t)
        renderLedStatus(t)
        renderFanStatus(t)
    }

    private fun maybeUpload(t: Telemetry) {
        if (lastUploadedAtMs == t.receivedAtMs) return
        lastUploadedAtMs = t.receivedAtMs
        val appContext = context?.applicationContext ?: return
        viewLifecycleOwner.lifecycleScope.launch {
            try {
                FlaskRepository.uploadTelemetry(appContext, t)
                loadHistory()
            } catch (e: CancellationException) {
                throw e
            } catch (_: Throwable) {
                // Keep the dashboard responsive even if Flask is temporarily unreachable.
            }
        }
    }

    private suspend fun loadHistory() {
        val binding = _binding ?: return
        val appContext = context?.applicationContext ?: return
        binding.tvTelemetryHistory.setText(R.string.dashboard_history_loading)
        val items = try {
            FlaskRepository.fetchTelemetryHistory(appContext)
        } catch (e: CancellationException) {
            throw e
        } catch (_: Throwable) {
            emptyList()
        }
        val activeBinding = _binding ?: return
        if (items.isEmpty()) {
            activeBinding.tvTelemetryHistory.setText(R.string.dashboard_history_empty)
            return
        }
        activeBinding.tvTelemetryHistory.text =
            items.joinToString("\n\n") { formatTelemetryHistoryRow(it) }
    }

    private fun formatTelemetryHistoryRow(item: TelemetryHistoryItem): String = buildString {
        append(BeijingTime.formatIsoUtcToBeijing(item.reportedAt))
        append("  T=")
        append(item.tempC?.let { "%.1f".format(it) } ?: "--")
        append("  H=")
        append(item.rhPct?.let { "%.1f".format(it) } ?: "--")
        append("%\nL=")
        append(item.ldrPctInv ?: 0)
        append("%  D=")
        append(if (item.distOk) item.distCm?.toString() ?: "--" else "--")
        append("cm  IR=")
        append(if (item.irBeam) getString(R.string.ir_clear) else getString(R.string.ir_blocked))
        append("  S=")
        append(item.servoDeg ?: 0)
        append(getString(R.string.unit_deg))
    }

    private fun bindLedControls() {
        binding.btnLedAuto.setOnClickListener { publishLedControl(auto = true, manualLevel = null) }
        binding.btnLedLow.setOnClickListener { publishLedControl(auto = false, manualLevel = 1) }
        binding.btnLedMid.setOnClickListener { publishLedControl(auto = false, manualLevel = 2) }
        binding.btnLedHigh.setOnClickListener { publishLedControl(auto = false, manualLevel = 3) }
    }

    private fun bindFanControls() {
        binding.btnFanStop.setOnClickListener { publishFanLevel(0) }
        binding.btnFanLow.setOnClickListener { publishFanLevel(1) }
        binding.btnFanMid.setOnClickListener { publishFanLevel(2) }
        binding.btnFanHigh.setOnClickListener { publishFanLevel(3) }
    }

    private fun publishFanLevel(level: Int) {
        if (!MqttManager.isConnected()) {
            toastOffline()
            return
        }
        val payload = JSONObject().apply {
            put("tb6612_level", level.coerceIn(0, 3))
        }.toString()
        val ok = MqttManager.publishCtrl(payload)
        if (!ok) {
            toastOffline()
            return
        }
        val label = fanLevelLabel(level)
        val status = getString(R.string.dashboard_fan_wait, label)
        binding.tvFanStatus.text = status
        toastShort(status)
    }

    private fun renderFanStatus(t: Telemetry) {
        binding.tvFanStatus.text = getString(
            R.string.dashboard_fan_status,
            fanLevelLabel(t.tb6612Level),
            t.tb6612Pct,
        )
        binding.btnFanStop.isEnabled = t.tb6612Level != 0
        binding.btnFanLow.isEnabled = t.tb6612Level != 1
        binding.btnFanMid.isEnabled = t.tb6612Level != 2
        binding.btnFanHigh.isEnabled = t.tb6612Level != 3
    }

    private fun fanLevelLabel(level: Int): String = when (level.coerceIn(0, 3)) {
        0 -> getString(R.string.dashboard_fan_stop)
        1 -> getString(R.string.dashboard_led_low) + "\u901f\u6863"
        2 -> getString(R.string.dashboard_led_mid) + "\u901f\u6863"
        else -> getString(R.string.dashboard_led_high) + "\u901f\u6863"
    }

    private fun bindServoControls() {
        binding.btnServoAuto.setOnClickListener { publishServoControl(auto = true, manualDeg = null) }
        binding.btnServo0.setOnClickListener { publishServoControl(auto = false, manualDeg = 0) }
        binding.btnServo90.setOnClickListener { publishServoControl(auto = false, manualDeg = 90) }
        binding.btnServo180.setOnClickListener { publishServoControl(auto = false, manualDeg = 180) }
    }

    private fun toastOffline() =
        Toast.makeText(requireContext(), R.string.th_msg_offline, Toast.LENGTH_SHORT).show()

    private fun toastShort(msg: String) =
        Toast.makeText(requireContext(), msg, Toast.LENGTH_SHORT).show()

    private fun publishServoControl(auto: Boolean, manualDeg: Int?) {
        if (!MqttManager.isConnected()) {
            toastOffline()
            return
        }
        val payload = JSONObject().apply {
            put("sg90_mode", if (auto) 0 else 1)
            if (!auto && manualDeg != null) {
                put("sg90_manual_deg", manualDeg)
            }
        }.toString()
        val ok = MqttManager.publishCtrl(payload)
        if (!ok) {
            toastOffline()
            return
        }
        val status = if (auto) {
            getString(R.string.dashboard_servo_wait_auto)
        } else {
            getString(R.string.dashboard_servo_wait_manual, manualDeg ?: 90)
        }
        binding.tvServoStatus.text = status
        toastShort(status)
    }

    private fun publishLedControl(auto: Boolean, manualLevel: Int?) {
        if (!MqttManager.isConnected()) {
            toastOffline()
            return
        }
        val payload = JSONObject().apply {
            put("hw269_mode", if (auto) 0 else 1)
            if (!auto && manualLevel != null) {
                put("hw269_level", manualLevel)
            }
        }.toString()
        val ok = MqttManager.publishCtrl(payload)
        if (!ok) {
            toastOffline()
            return
        }
        val status = if (auto) {
            getString(R.string.dashboard_led_wait_auto)
        } else {
            getString(R.string.dashboard_led_wait_manual, ledLevelLabel(manualLevel ?: 2))
        }
        binding.tvLedStatus.text = status
        toastShort(status)
    }

    private fun renderLedStatus(t: Telemetry) {
        binding.tvLedStatus.text = if (t.hw269Mode == 0) {
            getString(R.string.dashboard_led_status_auto, t.hw269Pct)
        } else {
            getString(
                R.string.dashboard_led_status_manual,
                ledLevelLabel(t.hw269Level),
                t.hw269Pct,
            )
        }
        binding.btnLedAuto.isEnabled = t.hw269Mode != 0
        binding.btnLedLow.isEnabled = !(t.hw269Mode == 1 && t.hw269Level == 1)
        binding.btnLedMid.isEnabled = !(t.hw269Mode == 1 && t.hw269Level == 2)
        binding.btnLedHigh.isEnabled = !(t.hw269Mode == 1 && t.hw269Level == 3)
    }

    private fun renderServoStatus(t: Telemetry) {
        binding.tvServoStatus.text = if (t.sg90Mode == 0) {
            getString(R.string.dashboard_servo_status_auto, t.servoDeg)
        } else {
            getString(
                R.string.dashboard_servo_status_manual,
                t.sg90ManualDeg,
                t.servoDeg,
            )
        }
        binding.btnServoAuto.isEnabled = t.sg90Mode != 0
        binding.btnServo0.isEnabled = !(t.sg90Mode == 1 && t.sg90ManualDeg == 0)
        binding.btnServo90.isEnabled = !(t.sg90Mode == 1 && t.sg90ManualDeg == 90)
        binding.btnServo180.isEnabled = !(t.sg90Mode == 1 && t.sg90ManualDeg == 180)
    }

    private fun ledLevelLabel(level: Int): String = when (level) {
        1 -> getString(R.string.dashboard_led_low)
        3 -> getString(R.string.dashboard_led_high)
        else -> getString(R.string.dashboard_led_mid)
    }
}
