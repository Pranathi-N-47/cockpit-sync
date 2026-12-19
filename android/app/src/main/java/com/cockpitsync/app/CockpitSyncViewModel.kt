package com.cockpitsync.app

import androidx.lifecycle.ViewModel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import org.json.JSONObject
import android.util.Log

class CockpitSyncViewModel : ViewModel() {
    private val _state = MutableStateFlow(ClusterState())
    val state: StateFlow<ClusterState> = _state.asStateFlow()

    fun setConnected(connected: Boolean) {
        _state.value = _state.value.copy(connected = connected, connecting = false, screen = if (connected) AppScreen.IGNITION else AppScreen.SCAN)
    }

    fun setIgnition(on: Boolean) {
        _state.value = _state.value.copy(ignitionOn = on, screen = if (on) AppScreen.DASHBOARD else AppScreen.IGNITION)
    }

    fun beginScan() { _state.value = _state.value.copy(scanning = true, screen = AppScreen.SCAN) }
    fun finishScan() { _state.value = _state.value.copy(scanning = false) }
    fun setDevice(name: String) { _state.value = _state.value.copy(scanning = false, deviceName = name) }
    fun beginConnecting() { _state.value = _state.value.copy(connecting = true, screen = AppScreen.CONNECTING) }

    fun applyTelemetry(line: String) {
        runCatching {
            val json = JSONObject(line.trim())
            if (json.optString("type") != "telemetry") return
            _state.value = _state.value.copy(
                fuelPercent = json.optDouble("fuel", 0.0).toFloat(),
                batteryVoltage = json.optDouble("battery_v", 0.0).toFloat(),
                speedKmh = json.optDouble("speed_kmh", 0.0).toFloat(),
                rpm = json.optDouble("rpm", 0.0).toFloat(),
                engineTempC = json.optDouble("engine_temp_c", 0.0).toFloat(),
                ignitionOn = json.optInt("ign", 0) != 0,
                lastUpdateMs = System.currentTimeMillis()
            )
        }.onFailure { Log.e("CockpitSyncBLE", "Telemetry parse failed: $line", it) }
    }
}
