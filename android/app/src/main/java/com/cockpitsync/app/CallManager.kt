package com.cockpitsync.app

import android.content.Context
import android.telecom.Call
import android.telephony.TelephonyCallback
import android.telephony.TelephonyManager
import android.app.PendingIntent

data class CallUpdate(val state: String, val name: String = "", val number: String = "")

object CallBridge {
    var listener: ((CallUpdate) -> Unit)? = null
    var activeCall: Call? = null
    var acceptAction: PendingIntent? = null
    var declineAction: PendingIntent? = null
    var notificationCallAccepted = false

    fun executeAction(action: String): Boolean = runCatching {
        val intent = when (action) {
            "accept" -> acceptAction
            "decline" -> declineAction
            else -> null
        } ?: return false
        intent.send()
        notificationCallAccepted = action == "accept"
        true
    }.getOrDefault(false)
}

class CallManager(context: Context) {
    private val manager = context.getSystemService(TelephonyManager::class.java)
    private val executor = context.mainExecutor
    private val callback = object : TelephonyCallback(), TelephonyCallback.CallStateListener {
        override fun onCallStateChanged(state: Int) {
            val value = when (state) {
                TelephonyManager.CALL_STATE_RINGING -> "INCOMING"
                TelephonyManager.CALL_STATE_OFFHOOK -> "ACTIVE"
                else -> "ENDED"
            }
            CallBridge.listener?.invoke(CallUpdate(value))
        }
    }

    fun start() { manager.registerTelephonyCallback(executor, callback) }
}
