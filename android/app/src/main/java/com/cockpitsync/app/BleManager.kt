package com.cockpitsync.app

import android.annotation.SuppressLint
import android.bluetooth.*
import android.bluetooth.le.*
import android.content.Context
import java.util.UUID

class BleManager(private val context: Context, private val found: (BluetoothDevice) -> Unit, private val connected: (Boolean) -> Unit, private val telemetry: (String) -> Unit) {
    private val adapter = BluetoothAdapter.getDefaultAdapter()
    private val scanner get() = adapter.bluetoothLeScanner
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(type: Int, result: ScanResult) { if (result.device.name == "CockpitSync") found(result.device) }
    }

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, state: Int) {
            if (state == BluetoothProfile.STATE_CONNECTED) { gatt = g; g.discoverServices() }
            else if (state == BluetoothProfile.STATE_DISCONNECTED) { connected(false); g.close(); gatt = null }
        }
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            val service = g.getService(UUID.fromString(Protocol.serviceUuid)) ?: return
            rx = service.getCharacteristic(UUID.fromString(Protocol.rxUuid))
            val tx = service.getCharacteristic(UUID.fromString(Protocol.txUuid)) ?: return
            g.setCharacteristicNotification(tx, true)
            tx.getDescriptor(UUID.fromString(CCCD))?.let { it.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE; g.writeDescriptor(it) }
            connected(true)
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) { telemetry(String(c.value, Charsets.UTF_8)) }
    }

    @SuppressLint("MissingPermission") fun scan() { scanner?.startScan(scanCallback) }
    @SuppressLint("MissingPermission") fun stopScan() { scanner?.stopScan(scanCallback) }
    @SuppressLint("MissingPermission") fun connect(device: BluetoothDevice) { stopScan(); gatt = device.connectGatt(context, false, callback) }
    @SuppressLint("MissingPermission") fun send(line: String) { rx?.let { it.value = (line.trimEnd() + "\n").toByteArray(); gatt?.writeCharacteristic(it) } }
    companion object { private const val CCCD = "00002902-0000-1000-8000-00805f9b34fb" }
}
