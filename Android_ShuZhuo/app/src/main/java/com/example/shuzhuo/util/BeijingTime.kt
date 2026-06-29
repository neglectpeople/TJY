package com.example.shuzhuo.util

import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

/** Display helpers fixed to China Standard Time (UTC+8), independent of phone default zone. */
object BeijingTime {
    private val ZONE: ZoneId = ZoneId.of("Asia/Shanghai")
    private val CLOCK: DateTimeFormatter =
        DateTimeFormatter.ofPattern("HH:mm:ss").withZone(ZONE)
    private val FULL: DateTimeFormatter =
        DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss").withZone(ZONE)

    fun formatClock(epochMs: Long): String =
        CLOCK.format(Instant.ofEpochMilli(epochMs))

    /**
     * Flask / MQTT history often uses `...T...Z` or naive UTC without `Z`.
     * Naive strings are interpreted as UTC then shown in Beijing.
     */
    fun formatIsoUtcToBeijing(iso: String): String {
        val s = iso.trim()
        if (s.isEmpty()) return ""
        return try {
            FULL.format(parseServerInstant(s))
        } catch (_: Exception) {
            s.take(19).replace("T", " ")
        }
    }

    private fun parseServerInstant(s: String): Instant {
        val t = s.trim().replace(" ", "T")
        return try {
            Instant.parse(t)
        } catch (_: Exception) {
            val base = t.removeSuffix("Z").removeSuffix("z")
            Instant.parse("${base}Z")
        }
    }
}
