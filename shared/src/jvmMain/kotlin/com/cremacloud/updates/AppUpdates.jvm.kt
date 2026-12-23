package com.cremacloud.updates

internal actual fun installedUpdateBuild(target: UpdateTarget): Int? {
    if (target != UpdateTarget.WINDOWS || !System.getProperty("os.name").startsWith("Windows", ignoreCase = true)) return null
    val version = runningAppVersion() ?: return null
    val parts = version.split(".").map { it.toIntOrNull() ?: return null }
    if (parts.size != 3 || parts.any { it !in 0..999 }) return null
    return parts[0] * 1_000_000 + parts[1] * 1_000 + parts[2]
}

internal actual fun runningAppVersion(): String? =
    object {}.javaClass.getResource("/creamcloud-update-version.txt")
        ?.openStream()?.bufferedReader()?.use { it.readLine() }

internal actual suspend fun checkAppUpdate(target: UpdateTarget): UpdateCheck =
    ReleaseFeed.check(target, installedUpdateBuild(target))

internal actual suspend fun downloadAppUpdate(
    target: UpdateTarget, release: UpdateRelease, progress: (Long) -> Unit
): String? {
    if (installedUpdateBuild(target) == null) return null
    val local = System.getenv("LOCALAPPDATA") ?: return null
    return ReleaseFeed.download(java.io.File(local, "CreamCloud/Updates"), target, release, progress)
}

internal actual fun installPermissionGranted(): Boolean = true
internal actual fun openInstallSourceSettings(): Boolean = false

internal actual suspend fun openVerifiedInstaller(target: UpdateTarget, release: UpdateRelease, path: String,
    stillIdle: () -> Boolean): UpdateHandoff {
    val current = installedUpdateBuild(target) ?: return UpdateHandoff.UNAVAILABLE
    if (target != UpdateTarget.WINDOWS || release.build <= current) return UpdateHandoff.UNAVAILABLE
    val local = System.getenv("LOCALAPPDATA") ?: return UpdateHandoff.UNAVAILABLE
    val file = java.io.File(path)
    if (!file.isFile) return UpdateHandoff.MISSING
    try {
        val outcome = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
            if (!ReleaseFeed.verifiedLocal(java.io.File(local,"CreamCloud/Updates"),target,release,file))
                return@withContext 1
            val launcher = ProcessHandle.current().info().command().orElse(null)?.let(::javaFile) ?: return@withContext 1
            if (!launcher.name.equals("Cream Cloud.exe", true) || !launcher.isFile) return@withContext 1
            val windows = System.getenv("SystemRoot") ?: return@withContext 1
            val powershell = java.io.File(windows, "System32/WindowsPowerShell/v1.0/powershell.exe")
            if (!powershell.isFile) return@withContext 1
            // Paths are supplied as environment values, never interpolated into a command.
            val script = """${'$'}ErrorActionPreference='Stop'
${'$'}a = Get-AuthenticodeSignature -LiteralPath ${'$'}env:CC_INSTALLED
${'$'}b = Get-AuthenticodeSignature -LiteralPath ${'$'}env:CC_CANDIDATE
if (${'$'}b.Status -eq 'NotSigned') { exit 4 }
if (${'$'}a.Status -ne 'Valid' -or ${'$'}b.Status -ne 'Valid' -or !${'$'}a.SignerCertificate -or !${'$'}b.SignerCertificate -or
    ${'$'}a.SignerCertificate.Thumbprint -ne ${'$'}b.SignerCertificate.Thumbprint) { exit 1 }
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
            val process = ProcessBuilder(powershell.absolutePath,"-NoLogo","-NoProfile","-NonInteractive","-Command",script)
                .redirectErrorStream(true).also {
                    it.environment()["CC_EXPECTED"] = release.version
                    it.environment()["CC_INSTALLED"] = launcher.canonicalPath
                    it.environment()["CC_CANDIDATE"] = file.canonicalPath
                }.start()
            try { if (process.waitFor(20,java.util.concurrent.TimeUnit.SECONDS)) process.exitValue() else 1 }
            finally { if (process.isAlive) process.destroyForcibly() }
        }
        if (outcome == 4) return UpdateHandoff.UNSIGNED
        if (outcome != 0) return UpdateHandoff.UNTRUSTED
        if (!stillIdle()) return UpdateHandoff.BUSY
        if (!java.awt.Desktop.isDesktopSupported()) return UpdateHandoff.UNAVAILABLE
        java.awt.Desktop.getDesktop().open(file)
        return UpdateHandoff.OPENED
    } catch (cancel: kotlinx.coroutines.CancellationException) { throw cancel }
      catch (_: Exception) { return UpdateHandoff.UNAVAILABLE }
}
private fun javaFile(path: String) = java.io.File(path)
