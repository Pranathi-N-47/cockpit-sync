package com.cockpitsync.app

data class ClusterState(
    val screen: AppScreen = AppScreen.SCAN,
    val connected: Boolean = false,
    val scanning: Boolean = false,
    val connecting: Boolean = false,
    val deviceName: String = "",
    val ignitionOn: Boolean = false,
    val fuelPercent: Float = 0f,
    val batteryVoltage: Float = 0f,
    val speedKmh: Float = 0f,
    val rpm: Float = 0f,
    val engineTempC: Float = 0f,
    val faults: List<String> = emptyList(),
    val lastUpdateMs: Long = 0L,
    val navigation: NavigationUpdate = NavigationUpdate(false, "NONE", "", "", "", ""),
    val call: CallUpdate = CallUpdate("NONE")
)

enum class AppScreen { SCAN, CONNECTING, IGNITION, DASHBOARD }
