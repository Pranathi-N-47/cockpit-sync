package com.cockpitsync.app

import android.telecom.Call
import android.telecom.InCallService
import android.provider.ContactsContract

class CockpitInCallService : InCallService() {
    override fun onCallAdded(call: Call) {
        CallBridge.activeCall = call
        val details = call.details
        val number = details.handle?.schemeSpecificPart.orEmpty()
        var name = ""
        contentResolver.query(
            ContactsContract.CommonDataKinds.Phone.CONTENT_FILTER_URI.buildUpon().appendPath(number).build(),
            arrayOf(ContactsContract.CommonDataKinds.Phone.DISPLAY_NAME), null, null, null
        )?.use { if (it.moveToFirst()) name = it.getString(0).orEmpty() }
        CallBridge.listener?.invoke(CallUpdate("INCOMING", name, number))
        call.registerCallback(object : Call.Callback() {
            override fun onStateChanged(call: Call, state: Int) {
                val value = when (state) {
                    Call.STATE_RINGING -> "INCOMING"
                    Call.STATE_ACTIVE -> "ACTIVE"
                    Call.STATE_DISCONNECTED -> "ENDED"
                    else -> "OUTGOING"
                }
                CallBridge.listener?.invoke(CallUpdate(value, "", call.details.handle?.schemeSpecificPart.orEmpty()))
            }
        })
    }
    override fun onCallRemoved(call: Call) { if (CallBridge.activeCall == call) CallBridge.activeCall = null }
}
