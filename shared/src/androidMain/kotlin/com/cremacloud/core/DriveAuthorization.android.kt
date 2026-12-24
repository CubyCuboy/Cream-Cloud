package com.cremacloud.core

import android.accounts.Account
import android.accounts.AccountManager
import android.app.Activity
import android.content.Context
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.ActivityResult
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalContext
import com.google.android.gms.auth.api.identity.AuthorizationRequest
import com.google.android.gms.auth.api.identity.Identity
import com.google.android.gms.common.api.Scope
import com.google.android.gms.tasks.Task
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

@Composable
internal actual fun rememberDriveAuthorization(): DriveAuthorization {
    val context = LocalContext.current
    val chooser = remember { DriveActivityResult() }
    val consent = remember { DriveActivityResult() }
    val accountLauncher = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult(), chooser::complete)
    val consentLauncher = rememberLauncherForActivityResult(ActivityResultContracts.StartIntentSenderForResult(), consent::complete)
    return remember(context) {
        AndroidDriveAuthorization(
            context,
            chooseAccount = {
                val intent = AccountManager.newChooseAccountIntent(
                    null, null, arrayOf("com.google"), null, null, null, null
                )
                chooser.await { accountLauncher.launch(intent) }
                    .data?.getStringExtra(AccountManager.KEY_ACCOUNT_NAME)
            },
            requestConsent = { request -> consent.await { consentLauncher.launch(request) } }
        )
    }
}

private class DriveActivityResult {
    private var pending: CompletableDeferred<ActivityResult>? = null

    fun complete(result: ActivityResult) {
        pending?.complete(result)
    }

    suspend fun await(launch: () -> Unit): ActivityResult {
        val result = CompletableDeferred<ActivityResult>()
        check(pending == null)
        pending = result
        try {
            launch()
            return result.await()
        } finally {
            pending = null
        }
    }
}

private class AndroidDriveAuthorization(
    context: Context,
    private val chooseAccount: suspend () -> String?,
    private val requestConsent: suspend (IntentSenderRequest) -> ActivityResult
) : DriveAuthorization {
    private val preferences = context.getSharedPreferences("google_drive", Context.MODE_PRIVATE)
    private val google = Identity.getAuthorizationClient(context)
    private val scopes = listOf(Scope(DRIVE_SCOPE))

    override fun savedAccount(): DriveAccount? {
        val email = preferences.getString("email", null) ?: return null
        val folder = preferences.getString("folder", null) ?: return null
        return DriveAccount(email, folder, preferences.getString("displayName",null), preferences.getString("photoUrl",null))
    }

    override suspend fun signIn(): String? {
        val email = chooseAccount() ?: return null
        val authorization = google.authorize(request(email)).await()
        val resolution = authorization.pendingIntent
        if (resolution == null) return authorization.accessToken
            ?: error(tr("android_drive_not_authorized"))
        val result = requestConsent(IntentSenderRequest.Builder(resolution).build())
        if (result.resultCode != Activity.RESULT_OK) return null
        return google.getAuthorizationResultFromIntent(result.data).accessToken
            ?: error(tr("android_drive_not_authorized"))
    }

    override suspend fun accessToken(account: DriveAccount): String =
        google.authorize(request(account.email)).await().accessToken
            ?: error(tr("android_drive_reauthorize"))

    override fun rememberAccount(account: DriveAccount) {
        preferences.edit().putString("email", account.email).putString("folder", account.folderId).putString("displayName",account.displayName).putString("photoUrl",account.photoUrl).apply()
    }

    override fun rememberProfile(account:DriveAccount) {
        if(savedAccount()?.email!=account.email || savedAccount()?.folderId!=account.folderId) return
        preferences.edit().putString("displayName",account.displayName).putString("photoUrl",account.photoUrl).apply()
    }

    override suspend fun signOut() {
        preferences.edit().clear().apply()
    }

    private fun request(email: String): AuthorizationRequest = AuthorizationRequest.builder()
        .setAccount(Account(email, "com.google"))
        .setRequestedScopes(scopes)
        .setOptOutIncludingGrantedScopes(true)
        .build()
}

private suspend fun <T> Task<T>.await(): T = suspendCancellableCoroutine { continuation ->
    addOnCompleteListener { result ->
        when {
            result.isCanceled -> continuation.cancel()
            result.isSuccessful -> continuation.resume(result.result)
            else -> continuation.resumeWithException(
                IllegalStateException(tr("android_drive_services_failed"), result.exception)
            )
        }
    }
}
