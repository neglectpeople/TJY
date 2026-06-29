package com.example.shuzhuo.data

import org.json.JSONObject

/**
 * Mirrors the JSON published by the F103 firmware on MQTT_PUBLISH_TOPIC:
 *
 *   {
 *     "dht_ok"     : 0|1,
 *     "t_c"        : float|null,
 *     "rh_pct"     : float|null,
 *     "ldr_raw"    : uint,
 *     "ldr_pct_inv": uint,            // 0..100 (already inverted/scaled)
 *     "dist_cm"    : uint,
 *     "dist_ok"    : 0|1,
 *     "ir_beam"    : 0|1,             // 1 = clear, 0 = blocked
 *     "srv_deg"    : 0..180,
 *     "sg90_mode"  : 0|1,             // 0 = auto, 1 = manual
 *     "sg90_manual_deg": 0..180,      // last commanded manual angle
 *     "hw269_mode" : 0|1,             // 0 = auto, 1 = manual
 *     "hw269_level": 1..3,            // manual low / mid / high
 *     "hw269_pct"  : 0..100
 *     "tb6612_level": 0..3,           // 0 = fan off, 1..3 low/mid/high
 *     "tb6612_pct" : 0..100
 *   }
 *
 * See User/main.c (EmqxTask) in the F103 project.
 */
data class Telemetry(
    val dhtOk: Boolean,
    val tempC: Double?,
    val rhPct: Double?,
    val ldrRaw: Int,
    val ldrPctInverted: Int,
    val distCm: Int,
    val distOk: Boolean,
    val irBeamClear: Boolean,
    val servoDeg: Int,
    val sg90Mode: Int,
    val sg90ManualDeg: Int,
    val hw269Mode: Int,
    val hw269Level: Int,
    val hw269Pct: Int,
    val tb6612Level: Int,
    val tb6612Pct: Int,
    val receivedAtMs: Long = System.currentTimeMillis(),
) {
    companion object {
        fun fromJson(payload: String): Telemetry? = try {
            val j = JSONObject(payload)
            Telemetry(
                dhtOk = j.optInt("dht_ok", 0) != 0,
                tempC = if (j.isNull("t_c")) null else j.optDouble("t_c"),
                rhPct = if (j.isNull("rh_pct")) null else j.optDouble("rh_pct"),
                ldrRaw = j.optInt("ldr_raw", 0),
                ldrPctInverted = j.optInt("ldr_pct_inv", 0).coerceIn(0, 100),
                distCm = j.optInt("dist_cm", 0),
                distOk = j.optInt("dist_ok", 0) != 0,
                irBeamClear = j.optInt("ir_beam", 1) != 0,
                servoDeg = j.optInt("srv_deg", 90).coerceIn(0, 180),
                sg90Mode = j.optInt("sg90_mode", 0).coerceIn(0, 1),
                sg90ManualDeg = j.optInt("sg90_manual_deg", 90).coerceIn(0, 180),
                hw269Mode = j.optInt("hw269_mode", 0).coerceIn(0, 1),
                hw269Level = j.optInt("hw269_level", 2).coerceIn(1, 3),
                hw269Pct = j.optInt("hw269_pct", 0).coerceIn(0, 100),
                tb6612Level = j.optInt("tb6612_level", 0).coerceIn(0, 3),
                tb6612Pct = j.optInt("tb6612_pct", 0).coerceIn(0, 100),
            )
        } catch (_: Throwable) {
            null
        }
    }
}
