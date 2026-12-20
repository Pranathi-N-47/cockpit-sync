package com.cockpitsync.app

data class NavigationUpdate(
    val active: Boolean,
    val direction: String,
    val distance: String,
    val eta: String,
    val remaining: String,
    val instruction: String
)

object NavigationBridge {
    var listener: ((NavigationUpdate) -> Unit)? = null
}
