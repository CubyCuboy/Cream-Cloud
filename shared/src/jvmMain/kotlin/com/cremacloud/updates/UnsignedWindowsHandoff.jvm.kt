package com.cremacloud.updates

import java.awt.Desktop
import java.io.File
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** A valid publisher is always preferable. The temporary exception applies
 * only if the *installed* launcher AND candidate are genuinely NotSigned.
 * A broken/invalid/unknown signature is never treated as unsigned. */
internal fun mayOpenUnsignedWindowsBeta(
    explicitlyAccepted: Boolean, installedSignature: String, candidateSignature: String,
    hashVerified: Boolean, familyMatches: Boolean, versionMatches: Boolean, idle: Boolean
): Boolean = explicitlyAccepted && installedSignature == "NotSigned" &&
    candidateSignature == "NotSigned" && hashVerified && familyMatches && versionMatches && idle

internal actual suspend fun openVerifiedUnsignedWindowsInstaller(
    target: UpdateTarget, release: UpdateRelease, path: String,
    explicitlyAccepted: Boolean, stillIdle: () -> Boolean
): UpdateHandoff {
    if (!explicitlyAccepted || target != UpdateTarget.WINDOWS) return UpdateHandoff.UNTRUSTED
    val current=installedUpdateBuild(target) ?: return UpdateHandoff.UNAVAILABLE
    if (release.build <= current) return UpdateHandoff.UNAVAILABLE
    val local=System.getenv("LOCALAPPDATA") ?: return UpdateHandoff.UNAVAILABLE
    val folder=File(local,"CreamCloud/Updates")
    val file=File(path)
    if (!file.isFile) return UpdateHandoff.MISSING
    try {
        val verified=withContext(Dispatchers.IO) {
            val feed = windowsSignedFeedDirectory() ?: return@withContext false
            if (ReleaseFeed.authorizedCachedRelease(feed,target,release) == null ||
                !ReleaseFeed.verifiedLocal(folder,target,release,file)) return@withContext false
            val launcher=ProcessHandle.current().info().command().orElse(null)?.let(::File)
                ?: return@withContext false
            if (!launcher.name.equals("Cream Cloud.exe",true) || !launcher.isFile) return@withContext false
            val windows=System.getenv("SystemRoot") ?: return@withContext false
            val powershell=File(windows,"System32/WindowsPowerShell/v1.0/powershell.exe")
            if(!powershell.isFile) return@withContext false
            // Read signature and MSI properties only. No installer execution in PowerShell.
            // Environment values are passed separately; no path or note is interpolated into code.
            val script="""${'$'}ErrorActionPreference='Stop'
${'$'}a = Get-AuthenticodeSignature -LiteralPath ${'$'}env:CC_INSTALLED
${'$'}b = Get-AuthenticodeSignature -LiteralPath ${'$'}env:CC_CANDIDATE
if (${'$'}a.Status -ne 'NotSigned' -or ${'$'}b.Status -ne 'NotSigned') { exit 1 }
${'$'}installer = New-Object -ComObject WindowsInstaller.Installer
${'$'}db = ${'$'}installer.GetType().InvokeMember('OpenDatabase','InvokeMethod',${'$'}null,${'$'}installer,@(${'$'}env:CC_CANDIDATE,0))
function ReadProperty(${'$'}key) {
    ${'$'}query = 'SELECT `Value` FROM `Property` WHERE `Property` = ''{0}''' -f ${'$'}key
    ${'$'}view = ${'$'}db.GetType().InvokeMember('OpenView','InvokeMethod',${'$'}null,${'$'}db,@(${'$'}query))
    ${'$'}null = ${'$'}view.GetType().InvokeMember('Execute','InvokeMethod',${'$'}null,${'$'}view,${'$'}null)
    ${'$'}record = ${'$'}view.GetType().InvokeMember('Fetch','InvokeMethod',${'$'}null,${'$'}view,${'$'}null)
    return ${'$'}record.GetType().InvokeMember('StringData','GetProperty',${'$'}null,${'$'}record,@(1))
}
if ((ReadProperty 'UpgradeCode') -ne '{9EEDE1C0-BD58-3BB0-94CC-4861398E39C6}' -or
    (ReadProperty 'ProductVersion') -ne ${'$'}env:CC_EXPECTED) { exit 1 }
exit 0"""
            val proc=ProcessBuilder(powershell.absolutePath,"-NoLogo","-NoProfile","-NonInteractive","-Command",script)
                .redirectErrorStream(true).also {
                    it.environment()["CC_EXPECTED"]=release.version
                    it.environment()["CC_INSTALLED"]=launcher.canonicalPath
                    it.environment()["CC_CANDIDATE"]=file.canonicalPath
                }.start()
            val eligible=try {proc.waitFor(20,TimeUnit.SECONDS) && proc.exitValue()==0}
                finally {if(proc.isAlive)proc.destroyForcibly()}
            // Recheck exact bytes immediately after the signature/family query.
            mayOpenUnsignedWindowsBeta(explicitlyAccepted,
                if(eligible) "NotSigned" else "Invalid", if(eligible) "NotSigned" else "Invalid",
                eligible && ReleaseFeed.verifiedLocal(folder,target,release,file),
                eligible,eligible,true)
        }
        if(!verified) return UpdateHandoff.UNTRUSTED
        if(!stillIdle()) return UpdateHandoff.BUSY
        if(!Desktop.isDesktopSupported() || !Desktop.getDesktop().isSupported(Desktop.Action.OPEN))
            return UpdateHandoff.UNAVAILABLE
        // Normal, visible Windows Installer handoff. No silent switches, privilege
        // changes, security setting changes, or bypass of UAC/SmartScreen.
        Desktop.getDesktop().open(file.canonicalFile)
        return UpdateHandoff.OPENED
    } catch(cancel:CancellationException) {throw cancel}
      catch(_:Exception) {return UpdateHandoff.UNAVAILABLE}
}
