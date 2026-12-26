package com.cremacloud.updates

internal actual suspend fun openVerifiedUnsignedWindowsInstaller(
    target: UpdateTarget, release: UpdateRelease, path: String,
    explicitlyAccepted: Boolean, stillIdle: () -> Boolean
): UpdateHandoff = UpdateHandoff.UNAVAILABLE
