package com.cockpitsync.app

import android.app.Notification
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification

class MapsNotificationService : NotificationListenerService() {
    private var lastCallKey = ""
    private var lastCallState = ""
    override fun onNotificationPosted(sbn: StatusBarNotification) {
        if (sbn.packageName != "com.google.android.apps.maps") {
            if (isCallNotification(sbn)) publishCall(sbn)
            return
        }
        val extras = sbn.notification.extras
        val title = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString().orEmpty()
        val text = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString().orEmpty()
        val subText = extras.getCharSequence(Notification.EXTRA_SUB_TEXT)?.toString().orEmpty()
        val combined = "$title $text $subText".trim()
        if (combined.isBlank()) return
        val safeTitle = ascii(title)
        val safeText = ascii(text)
        val safeSubText = ascii(subText)
        val distancePattern = Regex("\\b\\d+(?:\\.\\d+)?\\s*(?:m|km|ft|mi)\\b", RegexOption.IGNORE_CASE)
        val distance = distancePattern.find(combined)?.value.orEmpty()
        val instruction = distancePattern.replace(listOf(safeTitle, safeText).maxByOrNull { it.length }.orEmpty(), "").trim()
        NavigationBridge.listener?.invoke(
            NavigationUpdate(true, direction(combined), distance, safeSubText, "", instruction)
        )
    }

    private fun isCallNotification(sbn: StatusBarNotification): Boolean {
        val category = sbn.notification.category
        return category == Notification.CATEGORY_CALL ||
            sbn.packageName.contains("dialer", true) ||
            sbn.packageName == "com.android.phone" ||
            sbn.packageName == "com.samsung.android.incallui"
    }

    private fun publishCall(sbn: StatusBarNotification) {
        if (CallBridge.notificationCallAccepted || CallBridge.activeCall?.state == android.telecom.Call.STATE_ACTIVE) return
        val extras = sbn.notification.extras
        val title = extras.getCharSequence(Notification.EXTRA_TITLE)?.toString().orEmpty()
        val text = extras.getCharSequence(Notification.EXTRA_TEXT)?.toString().orEmpty()
        val value = ascii(if (title.isNotBlank()) title else text)
        cacheCallActions(sbn.notification)
        val combined = "$title $text".lowercase()
        val key = "$title|$text"
        val repeated = lastCallState == "INCOMING"
        val state = if (repeated || combined.contains("ongoing call") || combined.contains("call in progress") || combined.contains("active call")) "ACTIVE" else "INCOMING"
        lastCallKey = key
        lastCallState = state
        if (value.isNotBlank()) CallBridge.listener?.invoke(CallUpdate(state, value, ""))
    }

    private fun cacheCallActions(notification: Notification) {
        CallBridge.acceptAction = null
        CallBridge.declineAction = null
        notification.actions?.forEach { action ->
            val label = action.title?.toString()?.lowercase().orEmpty()
            when {
                label.contains("answer") || label.contains("accept") -> CallBridge.acceptAction = action.actionIntent
                label.contains("decline") || label.contains("reject") || label.contains("hang up") -> CallBridge.declineAction = action.actionIntent
            }
        }
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification) {
        if (sbn.packageName == "com.google.android.apps.maps") {
            NavigationBridge.listener?.invoke(NavigationUpdate(false, "NONE", "", "", "", ""))
        }
    }

    private fun direction(value: String): String = when {
        value.contains("u-turn", true) || value.contains("make a u", true) -> "UTURN"
        value.contains("roundabout", true) -> "ROUNDABOUT"
        value.contains("left", true) -> "LEFT"
        value.contains("right", true) -> "RIGHT"
        value.contains("destination", true) || value.contains("arrived", true) -> "DEST"
        else -> "STRAIGHT"
    }

    private fun ascii(value: String): String = value.filter { it.code in 32..126 }
}
