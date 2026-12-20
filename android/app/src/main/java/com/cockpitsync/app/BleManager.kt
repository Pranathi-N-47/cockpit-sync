package com.cockpitsync.app

import android.annotation.SuppressLint
import android.bluetooth.*
import android.bluetooth.le.*
import android.content.Context
import java.util.UUID

class BleManager(private val context: Context, private val found: (BluetoothDevice) -> Unit, private val connected: (Boolean) -> Unit, private val telemetry: (String) -> Unit, private val callAction: (String) -> Unit) {
    private val adapter = BluetoothAdapter.getDefaultAdapter()
    private val scanner get() = adapter.bluetoothLeScanner
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null
    private val notifyBuffer = StringBuilder()

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(type: Int, result: ScanResult) {
            val serviceFound = result.scanRecord?.serviceUuids?.any {
                it.uuid == UUID.fromString(Protocol.serviceUuid)
            } == true
            val nameFound = result.device.name == "MyVehicle" || result.scanRecord?.deviceName == "MyVehicle"
            if (serviceFound || nameFound) found(result.device)
        }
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
            tx.getDescriptor(UUID.fromString(CCCD))?.let {
                it.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                g.writeDescriptor(it)
            }
            connected(true)
        }
        override fun onDescriptorWrite(g: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            val line = String(c.value, Charsets.UTF_8)
            acceptNotification(line)
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            val line = String(value, Charsets.UTF_8)
            acceptNotification(line)
        }
    }

    private fun acceptNotification(fragment: String) {
        notifyBuffer.append(fragment)
        while (true) {
            val end = notifyBuffer.indexOf("\n")
            if (end < 0) break
            val line = notifyBuffer.substring(0, end).trim()
            notifyBuffer.delete(0, end + 1)
            if (line.isNotEmpty()) {
                val json = runCatching { org.json.JSONObject(line) }.getOrNull()
                if (json?.optString("type") == "ui_event" && json.optString("event") == "call_action") {
                    callAction(json.optString("action"))
                } else telemetry(line)
            }
        }
        if (notifyBuffer.length > 1024) notifyBuffer.clear()
    }

    @SuppressLint("MissingPermission") fun scan() { scanner?.startScan(scanCallback) }
    @SuppressLint("MissingPermission") fun stopScan() { scanner?.stopScan(scanCallback) }
    @SuppressLint("MissingPermission") fun connect(device: BluetoothDevice) { stopScan(); gatt = device.connectGatt(context, false, callback) }
    @SuppressLint("MissingPermission") fun disconnect() {
        stopScan()
        gatt?.disconnect()
        gatt?.close()
        gatt = null
        rx = null
        notifyBuffer.clear()
    }
    @SuppressLint("MissingPermission") fun send(line: String) {
        rx?.let {
            it.value = (line.trimEnd() + "\n").toByteArray()
            it.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            gatt?.writeCharacteristic(it)
        }
    }
    companion object { private const val CCCD = "00002902-0000-1000-8000-00805f9b34fb" }
}
