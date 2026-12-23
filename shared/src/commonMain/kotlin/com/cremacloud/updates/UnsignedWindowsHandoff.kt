package com.cremacloud.updates

/** Temporary, explicit handoff for this project's unsigned Windows beta.
 * Never used by an automatic search or a permission-resume flow. */
internal expect suspend fun openVerifiedUnsignedWindowsInstaller(
    target: UpdateTarget, release: UpdateRelease, path: String,
    explicitlyAccepted: Boolean, stillIdle: () -> Boolean
): UpdateHandoff
