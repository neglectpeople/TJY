package com.example.shuzhuo.ui.thresholds

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Toast
import androidx.fragment.app.Fragment
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.auth.UserStore
import com.example.shuzhuo.data.ConfigAck
import com.example.shuzhuo.data.SettingsStore
import com.example.shuzhuo.data.Thresholds
import com.example.shuzhuo.databinding.FragmentThresholdsBinding
import com.example.shuzhuo.databinding.ItemThresholdRowBinding
import com.example.shuzhuo.flask.FlaskRepository
import com.example.shuzhuo.flask.ThresholdHistoryItem
import com.example.shuzhuo.mqtt.MqttManager
import com.example.shuzhuo.util.BeijingTime
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

/**
 * Threshold editor: exposes every g_cfg_xxx the F103 firmware understands.
 *
 * "Apply" sends a diff JSON (changed keys only). "Restore defaults" fills
 * the form and publishes a full default JSON so the MCU matches the app.
 */
class ThresholdsFragment : Fragment() {

    private var _binding: FragmentThresholdsBinding? = null
    private val binding get() = _binding!!

    private lateinit var tempHigh: ItemThresholdRowBinding
    private lateinit var tempRecover: ItemThresholdRowBinding
    private lateinit var tempRepeat: ItemThresholdRowBinding
    private lateinit var irRepeat: ItemThresholdRowBinding
    private lateinit var irRestAfter: ItemThresholdRowBinding
    private lateinit var irRestRepeat: ItemThresholdRowBinding
    private lateinit var nearCm: ItemThresholdRowBinding
    private lateinit var nearRepeat: ItemThresholdRowBinding
    private lateinit var servoIdle: ItemThresholdRowBinding
    private lateinit var servoAlarm: ItemThresholdRowBinding

    private var working: Thresholds = Thresholds()

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        _binding = FragmentThresholdsBinding.inflate(inflater, container, false)

        tempHigh = bindRow(binding.rowTempHigh.root, R.string.th_temp_high)
        tempRecover = bindRow(binding.rowTempRecover.root, R.string.th_temp_recover)
        tempRepeat = bindRow(binding.rowTempRepeat.root, R.string.th_temp_repeat)

        irRepeat = bindRow(binding.rowIrRepeat.root, R.string.th_ir_repeat)
        irRestAfter = bindRow(binding.rowIrRestAfter.root, R.string.th_ir_rest_after)
        irRestRepeat = bindRow(binding.rowIrRestRepeat.root, R.string.th_ir_rest_repeat)

        nearCm = bindRow(binding.rowNearCm.root, R.string.th_hcsr04_near)
        nearRepeat = bindRow(binding.rowNearRepeat.root, R.string.th_near_repeat)

        servoIdle = bindRow(binding.rowServoIdle.root, R.string.th_sg90_idle)
        servoAlarm = bindRow(binding.rowServoAlarm.root, R.string.th_sg90_alarm)

        fillFrom(working)
        return binding.root
    }

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        binding.tvConfigAckStatus.setText(R.string.th_ack_empty)
        MqttManager.configAck.observe(viewLifecycleOwner) { ack ->
            ack ?: return@observe
            binding.tvConfigAckStatus.text = ack.asStatus()
        }
        viewLifecycleOwner.lifecycleScope.launch {
            FlaskRepository.fetchLatestThresholds(requireContext().applicationContext)?.let {
                working = it
                fillFrom(working)
            }
            loadThresholdHistory()
        }
        binding.btnReset.setOnClickListener { onResetToDeviceDefaults() }
        binding.btnApply.setOnClickListener { onApply() }
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }

    private fun bindRow(rootView: View, hintRes: Int): ItemThresholdRowBinding {
        val b = ItemThresholdRowBinding.bind(rootView)
        b.root.hint = getString(hintRes)
        return b
    }

    private fun fillFrom(t: Thresholds) {
        tempHigh.etValue.setText(formatFloat(t.tempHighC))
        tempRecover.etValue.setText(formatFloat(t.tempRecoverC))
        tempRepeat.etValue.setText(t.tempRepeatMs.toString())
        irRepeat.etValue.setText(t.irRepeatMs.toString())
        irRestAfter.etValue.setText(t.irRestAfterMs.toString())
        irRestRepeat.etValue.setText(t.irRestRepeatMs.toString())
        nearCm.etValue.setText(t.hcsr04NearCm.toString())
        nearRepeat.etValue.setText(t.nearRepeatMs.toString())
        servoIdle.etValue.setText(t.sg90IdleDeg.toString())
        servoAlarm.etValue.setText(t.sg90AlarmDeg.toString())
    }

    /** Restore factory defaults in the UI and push the full JSON to MQTT (and Flask log). */
    private fun onResetToDeviceDefaults() {
        working = Thresholds()
        fillFrom(working)
        if (!MqttManager.isConnected()) {
            toast(getString(R.string.th_reset_mqtt_skip))
            return
        }
        val defaults = Thresholds()
        val topic = SettingsStore.load(requireContext()).ctrlTopic
        if (!MqttManager.publishCtrl(defaults.toJson())) {
            toast(R.string.th_msg_offline)
            return
        }
        binding.tvConfigAckStatus.text =
            getString(R.string.th_ack_waiting, SettingsStore.configAckTopic(topic))
        val appContext = context?.applicationContext ?: return
        val username = UserStore.currentUser(requireContext())?.username
        viewLifecycleOwner.lifecycleScope.launch {
            try {
                FlaskRepository.saveThresholds(
                    context = appContext,
                    thresholds = defaults,
                    operatorName = username,
                    note = "mqtt reset defaults -> $topic",
                )
                loadThresholdHistory()
            } catch (e: CancellationException) {
                throw e
            } catch (_: Throwable) {
                // MQTT already succeeded; Flask is best-effort.
            }
        }
        toast(getString(R.string.th_reset_mqtt_ok))
    }

    private fun onApply() {
        val next = readFromInputs() ?: return
        if (!MqttManager.isConnected()) {
            toast(R.string.th_msg_offline)
            return
        }
        val diff = Thresholds.diffJson(working, next)
        if (diff == null) {
            toast(R.string.th_msg_no_change)
            return
        }
        val ok = MqttManager.publishCtrl(diff)
        if (ok) {
            working = next
            val topic = SettingsStore.load(requireContext()).ctrlTopic
            binding.tvConfigAckStatus.text =
                getString(R.string.th_ack_waiting, SettingsStore.configAckTopic(topic))
            val appContext = context?.applicationContext ?: return
            val username = UserStore.currentUser(requireContext())?.username
            viewLifecycleOwner.lifecycleScope.launch {
                try {
                    FlaskRepository.saveThresholds(
                        context = appContext,
                        thresholds = next,
                        operatorName = username,
                        note = "mqtt publish -> $topic",
                    )
                    loadThresholdHistory()
                } catch (e: CancellationException) {
                    throw e
                } catch (_: Throwable) {
                    // MQTT publish already succeeded; Flask history is best-effort.
                }
            }
            toast(getString(R.string.th_msg_ok, topic))
        } else {
            toast(R.string.th_msg_offline)
        }
    }

    private fun toast(resId: Int) =
        Toast.makeText(requireContext(), resId, Toast.LENGTH_SHORT).show()

    private fun toast(msg: String) =
        Toast.makeText(requireContext(), msg, Toast.LENGTH_SHORT).show()

    private fun readFromInputs(): Thresholds? = try {
        Thresholds(
            tempHighC = tempHigh.etValue.parseFloat() ?: working.tempHighC,
            tempRecoverC = tempRecover.etValue.parseFloat() ?: working.tempRecoverC,
            tempRepeatMs = tempRepeat.etValue.parseLong() ?: working.tempRepeatMs,
            irRepeatMs = irRepeat.etValue.parseLong() ?: working.irRepeatMs,
            irRestAfterMs = irRestAfter.etValue.parseLong() ?: working.irRestAfterMs,
            irRestRepeatMs = irRestRepeat.etValue.parseLong() ?: working.irRestRepeatMs,
            hcsr04NearCm = (nearCm.etValue.parseInt() ?: working.hcsr04NearCm).coerceIn(2, 400),
            nearRepeatMs = nearRepeat.etValue.parseLong() ?: working.nearRepeatMs,
            sg90IdleDeg = (servoIdle.etValue.parseInt() ?: working.sg90IdleDeg).coerceIn(0, 180),
            sg90AlarmDeg = (servoAlarm.etValue.parseInt() ?: working.sg90AlarmDeg).coerceIn(0, 180),
        )
    } catch (_: Throwable) {
        toast(R.string.th_msg_no_change)
        null
    }

    private fun android.widget.EditText.parseFloat(): Float? =
        text?.toString()?.trim()?.toFloatOrNull()

    private fun android.widget.EditText.parseInt(): Int? =
        text?.toString()?.trim()?.toIntOrNull()

    private fun android.widget.EditText.parseLong(): Long? =
        text?.toString()?.trim()?.toLongOrNull()

    private fun formatFloat(v: Float): String =
        if (v == v.toInt().toFloat()) v.toInt().toString() else "%.1f".format(v)

    private suspend fun loadThresholdHistory() {
        val binding = _binding ?: return
        val appContext = context?.applicationContext ?: return
        binding.tvThresholdHistory.setText(R.string.th_history_loading)
        val items = try {
            FlaskRepository.fetchThresholdHistory(appContext)
        } catch (e: CancellationException) {
            throw e
        } catch (_: Throwable) {
            emptyList()
        }
        val activeBinding = _binding ?: return
        if (items.isEmpty()) {
            activeBinding.tvThresholdHistory.setText(R.string.th_history_empty)
            return
        }
        activeBinding.tvThresholdHistory.text = items.joinToString("\n\n") { item -> item.asSummary() }
    }

    private fun ThresholdHistoryItem.asSummary(): String = buildString {
        append(itemHeader())
        append("\n")
        append("T=")
        append(tempHighC ?: "--")
        append("/")
        append(tempRecoverC ?: "--")
        append("C  IR=")
        append(irRepeatMs ?: "--")
        append("ms  Near=")
        append(hcsr04NearCm ?: "--")
        append("cm")
        append("\n")
        append("Servo=")
        append(sg90IdleDeg ?: "--")
        append("/")
        append(sg90AlarmDeg ?: "--")
        append("  By=")
        append(operatorName ?: "system")
    }

    private fun ThresholdHistoryItem.itemHeader(): String =
        BeijingTime.formatIsoUtcToBeijing(createdAt)

    private fun ConfigAck.asStatus(): String {
        val time = BeijingTime.formatClock(receivedAtMs)
        return getString(
            R.string.th_ack_ok,
            time,
            thresholds.hcsr04NearCm,
            thresholds.sg90IdleDeg,
            thresholds.sg90AlarmDeg,
            applied,
            ctrlMsgCount,
        )
    }
}
