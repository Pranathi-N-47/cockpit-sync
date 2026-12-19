package com.cockpitsync.app

import android.Manifest
import android.bluetooth.BluetoothDevice
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import androidx.activity.viewModels
import kotlin.math.cos
import kotlin.math.sin

class MainActivity : ComponentActivity() {
    private val vm: CockpitSyncViewModel by viewModels()
    private var commandSequence = 0L
    private lateinit var ble: BleManager
    private val devices = mutableStateListOf<BluetoothDevice>()
    private val permissionRequest = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { startScan() }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        ble = BleManager(this, { d -> if (devices.none { it.address == d.address }) devices.add(d) }, { vm.setConnected(it) }, { vm.applyTelemetry(it) })
        setContent { App(vm) }
        if (android.os.Build.VERSION.SDK_INT >= 31) permissionRequest.launch(arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)) else startScan()
    }

    private fun startScan() {
        vm.beginScan()
        ble.scan()
    }

    @Composable private fun App(vm: CockpitSyncViewModel) {
        val state by vm.state.collectAsState()
        MaterialTheme(colorScheme = darkColorScheme()) {
            Box(Modifier.fillMaxSize().background(Color(0xFF090D16)).padding(vertical = 38.dp)) {
                when (state.screen) {
                    AppScreen.SCAN -> ScanScreen(state.scanning, devices, { vm.setDevice(it.name ?: it.address); vm.beginConnecting(); ble.connect(it) }, ::startScan)
                    AppScreen.CONNECTING -> Center("Connecting to CockpitSync…")
                    AppScreen.IGNITION -> IgnitionScreen(state.deviceName) { on -> sendIgnition(on); vm.setIgnition(on) }
                    AppScreen.DASHBOARD -> Dashboard(state) { on -> sendIgnition(on); vm.setIgnition(on) }
                }
            }
        }
    }

    private fun sendIgnition(on: Boolean) {
        commandSequence += 1
        val timestamp = android.os.SystemClock.elapsedRealtime()
        ble.send("{\"type\":\"ignition\",\"seq\":$commandSequence,\"ts\":$timestamp,\"state\":\"${if (on) "ON" else "OFF"}\"}")
    }
}

@Composable private fun Center(text: String) { Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { Text(text, color = Color.White) } }

@Composable private fun ScanScreen(scanning: Boolean, devices: List<BluetoothDevice>, connect: (BluetoothDevice) -> Unit, scan: () -> Unit) {
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        Column(Modifier.fillMaxWidth().padding(20.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            Text("CockpitSync", color = Color.White, style = MaterialTheme.typography.headlineMedium)
            Text(if (scanning) "Scanning for device…" else "Select a device", color = Color.LightGray)
            Spacer(Modifier.height(12.dp))
            Button(onClick = scan, enabled = !scanning) { Text(if (scanning) "SCANNING" else "SCAN") }
            LazyColumn(Modifier.fillMaxWidth().heightIn(max = 240.dp)) {
                items(devices) { device ->
                    Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                        Text(device.name ?: device.address, color = Color.White)
                        Button(onClick = { connect(device) }) { Text("CONNECT") }
                    }
                }
            }
        }
    }
}

@Composable private fun IgnitionScreen(device: String, setIgnition: (Boolean) -> Unit) { Column(Modifier.fillMaxSize(), Arrangement.Center, Alignment.CenterHorizontally) { Text("Connected to $device", color = Color(0xFF22C55E)); Spacer(Modifier.height(20.dp)); Button(onClick = { setIgnition(true) }) { Text("TURN ON") } } }

@Composable private fun Dashboard(state: ClusterState, setIgnition: (Boolean) -> Unit) {
    Column(Modifier.fillMaxSize().padding(8.dp)) {
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Text("CockpitSync", color = Color.White); Text("CONNECTED", color = Color(0xFF22C55E)) }
        Row(Modifier.weight(1f)) { Dial("SPEED", state.speedKmh, 200f, "%.0f km/h", Modifier.weight(1.2f)); Column(Modifier.weight(.8f)) { Dial("RPM", state.rpm, 8000f, "%.0f", Modifier.weight(1f)); Dial("FUEL", state.fuelPercent, 100f, "%.0f %%", Modifier.weight(1f)) } }
        Meter("BATTERY", state.batteryVoltage, 18f, "%.1f V")
        Meter("ENGINE TEMP", state.engineTempC, 130f, "%.0f °C")
        Button(onClick = { setIgnition(false) }, Modifier.fillMaxWidth()) { Text("TURN OFF") }
    }
}

@Composable private fun Dial(label: String, value: Float, max: Float, format: String, modifier: Modifier) {
    Column(modifier.padding(4.dp), horizontalAlignment = Alignment.CenterHorizontally) { Text(label, color = Color.LightGray); Canvas(Modifier.size(140.dp)) { val c = Offset(size.width / 2, size.height / 2); val r = size.minDimension / 2 - 10; val p = (value / max).coerceIn(0f, 1f); drawArc(Color(0xFF1E293B), 135f, 270f, false, style = Stroke(8f)); drawArc(Color(0xFF06B6D4), 135f, 270f * p, false, style = Stroke(8f)); val a = Math.toRadians((135 + 270 * p).toDouble()); drawLine(color = Color.White, start = c, end = Offset(c.x + r * cos(a).toFloat(), c.y + r * sin(a).toFloat()), strokeWidth = 3f, cap = StrokeCap.Round) }; Text(format.format(value), color = Color.White) }
}

@Composable private fun Meter(label: String, value: Float, max: Float, format: String) { Column(Modifier.fillMaxWidth().padding(vertical = 2.dp)) { Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Text(label, color = Color.LightGray); Text(format.format(value), color = Color.White) }; LinearProgressIndicator(progress = { (value / max).coerceIn(0f, 1f) }, Modifier.fillMaxWidth(), color = Color(0xFF06B6D4)) } }
