package com.cockpitsync.app

import android.Manifest
import android.bluetooth.BluetoothDevice
import android.os.Bundle
import android.provider.Settings
import android.content.Intent
import android.graphics.Paint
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
import androidx.compose.animation.core.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.unit.dp
import androidx.lifecycle.viewmodel.compose.viewModel
import androidx.activity.viewModels
import kotlin.math.cos
import kotlin.math.sin
import org.json.JSONObject

class MainActivity : ComponentActivity() {
    private val vm: CockpitSyncViewModel by viewModels()
    private var commandSequence = 0L
    private lateinit var ble: BleManager
    private lateinit var callManager: CallManager
    private val devices = mutableStateListOf<BluetoothDevice>()
    private val permissionRequest = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { startScan() }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        ble = BleManager(this, { d -> if (devices.none { it.address == d.address }) devices.add(d) }, { vm.setConnected(it) }, { vm.applyTelemetry(it) }) { action ->
            val executed = CallBridge.executeAction(action)
            if (executed) {
                val current = vm.state.value.call
                val update = if (action == "accept") {
                    CallUpdate("ACTIVE", current.name, current.number)
                } else {
                    CallUpdate("ENDED", current.name, current.number)
                }
                CallBridge.listener?.invoke(update)
            } else {
                when (action) {
                    "accept" -> CallBridge.activeCall?.answer(0)
                    "decline" -> CallBridge.activeCall?.disconnect()
                }
            }
        }
        callManager = CallManager(this)
        var lastCall = CallUpdate("NONE")
        CallBridge.listener = { update ->
            val merged = update.copy(
                name = update.name.ifBlank { lastCall.name },
                number = update.number.ifBlank { lastCall.number }
            )
            lastCall = merged
            vm.setCall(merged)
            sendCall(merged)
        }
        NavigationBridge.listener = { update ->
            vm.setNavigation(update)
            if (::ble.isInitialized) sendNavigation(update)
        }
        setContent { App(vm) }
        if (android.os.Build.VERSION.SDK_INT >= 31) permissionRequest.launch(arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.READ_PHONE_STATE, Manifest.permission.READ_CONTACTS)) else startScan()
        callManager.start()
    }

    private fun startScan() {
        vm.beginScan()
        ble.scan()
    }

    @Composable private fun App(vm: CockpitSyncViewModel) {
        val state by vm.state.collectAsState()
        MaterialTheme(colorScheme = lightColorScheme(primary = Color(0xFF0284C7), secondary = Color(0xFF0369A1), tertiary = Color(0xFF22C55E))) {
            Box(Modifier.fillMaxSize().background(Color.White).padding(vertical = 38.dp)) {
                when (state.screen) {
                    AppScreen.SCAN -> ScanScreen(state.scanning, devices, { vm.setDevice(it.name ?: it.address); vm.beginConnecting(); ble.connect(it) }, ::startScan) { startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) }
                    AppScreen.CONNECTING -> Center("Connecting to CockpitSync…")
                    AppScreen.IGNITION -> IgnitionScreen(
                        state.deviceName,
                        { on -> sendIgnition(on); vm.setIgnition(on) },
                        { ble.disconnect(); vm.disconnected() }
                    )
                    AppScreen.DASHBOARD -> Dashboard(
                        state,
                        { on -> sendIgnition(on); vm.setIgnition(on) },
                        { ble.disconnect(); vm.disconnected() }
                    )
                }
            }
        }
    }

    private fun sendIgnition(on: Boolean) {
        commandSequence += 1
        val timestamp = android.os.SystemClock.elapsedRealtime()
        ble.send("{\"type\":\"ignition\",\"seq\":$commandSequence,\"ts\":$timestamp,\"state\":\"${if (on) "ON" else "OFF"}\"}")
    }

    private fun sendNavigation(update: NavigationUpdate) {
        commandSequence += 1
        val ts = android.os.SystemClock.elapsedRealtime()
        fun quote(value: String) = JSONObject.quote(value)
        ble.send("{\"type\":\"nav\",\"seq\":$commandSequence,\"ts\":$ts,\"active\":${if (update.active) 1 else 0},\"avail\":1,\"dir\":${quote(update.direction)},\"dist\":${quote(update.distance)},\"eta\":${quote(update.eta)},\"rem\":${quote(update.remaining)},\"instr\":${quote(update.instruction)}}")
    }

    private fun sendCall(update: CallUpdate) {
        if (!::ble.isInitialized) return
        commandSequence += 1
        val ts = android.os.SystemClock.elapsedRealtime()
        ble.send("{\"type\":\"call\",\"seq\":$commandSequence,\"ts\":$ts,\"state\":${JSONObject.quote(update.state)},\"ctrl\":1,\"name\":${JSONObject.quote(update.name)},\"number\":${JSONObject.quote(update.number)}}")
    }
}

@Composable private fun Center(text: String) { Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { Text(text, color = Color(0xFF0F172A)) } }

@Composable private fun ScanScreen(scanning: Boolean, devices: List<BluetoothDevice>, connect: (BluetoothDevice) -> Unit, scan: () -> Unit, enableNavigation: () -> Unit) {
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        Column(Modifier.fillMaxWidth().padding(20.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            Text("CockpitSync", color = Color(0xFF0F172A), style = MaterialTheme.typography.headlineMedium)
            Text(if (scanning) "Scanning for device…" else "Select a device", color = Color.LightGray)
            Spacer(Modifier.height(12.dp))
            Button(onClick = scan, enabled = !scanning) { Text(if (scanning) "SCANNING" else "SCAN") }
            TextButton(onClick = enableNavigation) { Text("ENABLE MAPS NAVIGATION") }
            LazyColumn(Modifier.fillMaxWidth().heightIn(max = 240.dp)) {
                items(devices) { device ->
                    Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                        Text(device.name ?: device.address, color = Color(0xFF0F172A))
                        Button(onClick = { connect(device) }) { Text("CONNECT") }
                    }
                }
            }
        }
    }
}

@Composable private fun IgnitionScreen(device: String, setIgnition: (Boolean) -> Unit, disconnect: () -> Unit) {
    Column(Modifier.fillMaxSize(), Arrangement.Center, Alignment.CenterHorizontally) {
        Text("Connected to $device", color = Color(0xFF22C55E))
        Spacer(Modifier.height(20.dp))
        Button(onClick = { setIgnition(true) }) { Text("TURN ON") }
        Spacer(Modifier.height(8.dp))
        OutlinedButton(onClick = disconnect) { Text("DISCONNECT") }
    }
}

@Composable private fun Dashboard(state: ClusterState, setIgnition: (Boolean) -> Unit, disconnect: () -> Unit) {
    Column(Modifier.fillMaxSize().padding(8.dp)) {
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Text("CockpitSync", color = Color(0xFF0F172A)); Text("CONNECTED", color = Color(0xFF22C55E)) }
        WarningBanner(state.faults)
        if (state.call.state == "INCOMING") Text("Incoming call${state.call.name.takeIf { it.isNotBlank() }?.let { " from $it" } ?: ""}", color = Color(0xFFEF4444), style = MaterialTheme.typography.titleMedium)
        if (state.navigation.active) Text("${state.navigation.direction}: ${state.navigation.instruction}", color = Color(0xFF0284C7), style = MaterialTheme.typography.labelLarge)
        Dial("SPEED", state.speedKmh, 200f, "%.0f km/h", Modifier.fillMaxWidth().weight(1.5f), 140f)
        Row(Modifier.fillMaxWidth().weight(1f)) {
            Dial("RPM", state.rpm, 8000f, "%.0f", Modifier.weight(1f), 7000f)
            Dial("FUEL", state.fuelPercent, 100f, "%.0f %%", Modifier.weight(1f), 10f, true)
        }
        Meter("BATTERY", state.batteryVoltage, 18f, "%.1f V", state.batteryVoltage < 9.6f || state.batteryVoltage > 14.7f)
        Meter("ENGINE TEMP", state.engineTempC, 130f, "%.0f °C", state.engineTempC > 105f)
        Button(onClick = { setIgnition(false) }, Modifier.fillMaxWidth()) { Text("TURN OFF") }
        OutlinedButton(onClick = disconnect, Modifier.fillMaxWidth()) { Text("DISCONNECT") }
    }
}

@Composable private fun Dial(label: String, value: Float, max: Float, format: String, modifier: Modifier, warningAt: Float, lowWarning: Boolean = false) {
    Column(modifier.padding(4.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Text(label, color = Color.LightGray)
        Canvas(Modifier.fillMaxSize().weight(1f).padding(4.dp)) {
            val c = Offset(size.width / 2, size.height / 2)
            val r = size.minDimension / 2 - 12
            val p = (value / max).coerceIn(0f, 1f)
            drawArc(Color(0xFF334155), 135f, 270f, false, style = Stroke(12f))
            val warning = if (lowWarning) value <= warningAt else value > warningAt
            val arcColor = when {
                warning -> Color(0xFFFF5577)
                label == "RPM" && value >= 6000f -> Color(0xFFFFB020)
                label == "FUEL" -> Color(0xFF22D36B)
                else -> Color(0xFF0284C7)
            }
            drawArc(arcColor, 135f, 270f * p, false, style = Stroke(12f))
            repeat(11) { i ->
                val a = Math.toRadians((135 + i * 27).toDouble())
                drawLine(Color(0xFF334155), Offset(c.x + (r - 2) * cos(a).toFloat(), c.y + (r - 2) * sin(a).toFloat()), Offset(c.x + (r - 12) * cos(a).toFloat(), c.y + (r - 12) * sin(a).toFloat()), 2.5f)
                if (label == "SPEED") {
                    val paint = Paint().apply { color = android.graphics.Color.rgb(15, 23, 42); textSize = 13f; textAlign = Paint.Align.CENTER; isAntiAlias = true }
                    val number = (i * 20).toString()
                    drawContext.canvas.nativeCanvas.drawText(number, c.x + (r - 27) * cos(a).toFloat(), c.y + (r - 27) * sin(a).toFloat() + 5f, paint)
                }
            }
            val a = Math.toRadians((135 + 270 * p).toDouble())
            drawLine(Color(0xFF0F172A), c, Offset(c.x + (r - 18) * cos(a).toFloat(), c.y + (r - 18) * sin(a).toFloat()), 4f, cap = StrokeCap.Round)
            drawCircle(Color(0xFF0F172A), 6f, c)
        }
        Text(format.format(value), color = Color(0xFF0F172A), style = MaterialTheme.typography.titleMedium)
    }
}

@Composable private fun Meter(label: String, value: Float, max: Float, format: String, warning: Boolean) {
    val color = when {
        warning -> Color(0xFFFF5577)
        label == "ENGINE TEMP" && value >= 100f -> Color(0xFFFFB020)
        label == "ENGINE TEMP" && value < 75f -> Color(0xFF0369A1)
        else -> Color(0xFF22D36B)
    }
    Column(Modifier.fillMaxWidth().padding(vertical = 2.dp)) {
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Text(label, color = Color(0xFF334155)); Text(format.format(value), color = if (warning) color else Color(0xFF0F172A)) }
        LinearProgressIndicator(progress = { (value / max).coerceIn(0f, 1f) }, Modifier.fillMaxWidth().height(10.dp), color = color)
    }
}

@Composable private fun WarningBanner(warnings: List<String>) {
    if (warnings.isEmpty()) return
    val transition = rememberInfiniteTransition(label = "warning")
    val alpha by transition.animateFloat(0.35f, 1f, infiniteRepeatable(tween(450), RepeatMode.Reverse), label = "warningFlash")
    Surface(color = Color(0xFFFF2638).copy(alpha = alpha), modifier = Modifier.fillMaxWidth().padding(bottom = 4.dp)) {
        Text("⚠  " + warnings.joinToString("  •  "), color = Color.White, style = MaterialTheme.typography.labelLarge, modifier = Modifier.padding(8.dp))
    }
}
