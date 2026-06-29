package com.example.shuzhuo.ui.desk

import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.ArrayAdapter
import androidx.fragment.app.Fragment
import androidx.lifecycle.lifecycleScope
import com.example.shuzhuo.R
import com.example.shuzhuo.databinding.FragmentDeskUsageBinding
import com.example.shuzhuo.flask.FlaskRepository
import com.example.shuzhuo.flask.IrBlockedSessionItem
import com.example.shuzhuo.util.BeijingTime
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch

/**
 * Query Flask for periods where the IR beam was blocked (treated as desk-in-use),
 * with per-session aggregates from stored telemetry.
 */
class DeskUsageFragment : Fragment() {

    private var _binding: FragmentDeskUsageBinding? = null
    private val binding get() = _binding!!

    private val hourValues = intArrayOf(24, 168, 720)

    override fun onCreateView(
        inflater: LayoutInflater,
        container: ViewGroup?,
        savedInstanceState: Bundle?,
    ): View {
        _binding = FragmentDeskUsageBinding.inflate(inflater, container, false)
        return binding.root
    }

    override fun onViewCreated(view: View, savedInstanceState: Bundle?) {
        super.onViewCreated(view, savedInstanceState)
        binding.tvHint.setText(R.string.desk_usage_hint)

        val labels = resources.getStringArray(R.array.desk_hours_labels)
        binding.spinnerHours.adapter = ArrayAdapter(
            requireContext(),
            android.R.layout.simple_spinner_dropdown_item,
            labels.toList(),
        )
        binding.spinnerHours.setSelection(1)

        binding.btnRefresh.setOnClickListener { load() }
        binding.tvContent.text = getString(R.string.desk_usage_loading)
        load()
    }

    override fun onDestroyView() {
        super.onDestroyView()
        _binding = null
    }

    private fun load() {
        val hours = hourValues.getOrElse(binding.spinnerHours.selectedItemPosition) { 168 }
        binding.btnRefresh.isEnabled = false
        binding.tvContent.setText(R.string.desk_usage_loading)
        val appContext = requireContext().applicationContext
        viewLifecycleOwner.lifecycleScope.launch {
            try {
                val list = FlaskRepository.fetchIrBlockedSessions(appContext, hours = hours)
                binding.tvContent.text = if (list.isEmpty()) {
                    getString(R.string.desk_usage_empty)
                } else {
                    list.mapIndexed { idx, s -> formatSession(idx + 1, s) }
                        .joinToString("\n\n")
                }
            } catch (e: CancellationException) {
                throw e
            } catch (t: Throwable) {
                binding.tvContent.text = getString(R.string.desk_usage_error, t.message ?: "")
            } finally {
                binding.btnRefresh.isEnabled = true
            }
        }
    }

    private fun formatSession(index: Int, s: IrBlockedSessionItem): String = buildString {
        val start = BeijingTime.formatIsoUtcToBeijing(s.startedAt)
        val endLabel = when {
            s.ongoing -> getString(R.string.desk_usage_session_ongoing)
            s.endedAt != null -> BeijingTime.formatIsoUtcToBeijing(s.endedAt)
            else -> getString(R.string.desk_usage_na)
        }
        appendLine("【$index】 $start  →  $endLabel")
        val sec = (s.durationMs / 1000L).toInt().coerceAtLeast(0)
        appendLine(getString(R.string.desk_usage_line_duration, sec, s.sampleCount))

        val tAvg = s.tempAvgC?.let { "%.1f".format(it) } ?: getString(R.string.desk_usage_na)
        val tMax = s.tempMaxC?.let { "%.1f".format(it) } ?: getString(R.string.desk_usage_na)
        appendLine(getString(R.string.desk_usage_line_temp, tAvg, tMax))

        val rh = s.rhAvgPct?.let { "%.1f".format(it) } ?: getString(R.string.desk_usage_na)
        appendLine(getString(R.string.desk_usage_line_rh, rh))

        val dMin = s.distMinCm?.toString() ?: getString(R.string.desk_usage_na)
        val dMax = s.distMaxCm?.toString() ?: getString(R.string.desk_usage_na)
        appendLine(getString(R.string.desk_usage_line_dist, dMin, dMax))

        val srv = s.servoDegLast?.toString() ?: getString(R.string.desk_usage_na)
        append(getString(R.string.desk_usage_line_servo, srv))
    }
}
