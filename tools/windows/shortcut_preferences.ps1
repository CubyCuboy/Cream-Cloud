param([Parameter(Mandatory)][string]$Msi, [switch]$VerifyOnly)
# Modify only the unsigned staging MSI before signing; never install/run the product.
# Store choices as x or x1 (MSI treats a registry value starting with # specially).
$ErrorActionPreference='Stop'
# A Gradle daemon launched from PowerShell 7 may pass PS7 modules to Windows
# PowerShell 5.1. Use only this host's own trusted system modules in this child.
$env:PSModulePath = [IO.Path]::Combine($PSHOME,'Modules')
$file=Get-Item -LiteralPath $Msi
if (!$VerifyOnly -and (Get-AuthenticodeSignature -LiteralPath $file.FullName).Status -ne 'NotSigned') {
    throw 'Refusing to modify a signed MSI. Configure shortcuts before signing.'
}
$wi=New-Object -ComObject WindowsInstaller.Installer
$db=$wi.OpenDatabase($file.FullName, $(if($VerifyOnly){0}else{1}))
function Rows($sql){
    $v=$db.OpenView($sql);[void]$v.Execute()
    while($r=$v.Fetch()){ ,$r }
    [void]$v.Close()
}
function RunSql($sql){ $v=$db.OpenView($sql);[void]$v.Execute();[void]$v.Close() }
function AssertOne($sql,$msg){ $rows=@(Rows $sql); if($rows.Count -ne 1){throw $msg}; return $rows[0] }
$old=AssertOne "SELECT ``Value`` FROM ``Property`` WHERE ``Property``='UpgradeCode'" 'Invalid UpgradeCode'
if($old.StringData(1) -ine '{9EEDE1C0-BD58-3BB0-94CC-4861398E39C6}') {throw 'Incompatible upgrade family'}
$entries=@(@('Desk','JP_INSTALL_DESKTOP_SHORTCUT'),@('Start','JP_INSTALL_STARTMENU_SHORTCUT'))
# Primary launcher is an always-installed stable component, not either optional shortcut.
$executables=@(Rows 'SELECT `FileName`,`Component_` FROM `File`'|? {($_.StringData(1) -split '\|')[-1] -ieq 'Cream Cloud.exe'})
if($executables.Count -ne 1){throw 'Unable to identify the unique primary launcher'}
$primary=$executables[0].StringData(2)
$registryKey='Software\CreamCloud\Installer'
$prior=@(Rows "SELECT ``Registry`` FROM ``Registry`` WHERE ``Registry``='CcPrefDesk'")
if(!$VerifyOnly -and !$prior.Count){
    $secure=(AssertOne "SELECT ``Value`` FROM ``Property`` WHERE ``Property``='SecureCustomProperties'" 'Missing secure property list').StringData(1)
    $secure=(($secure -split ';') + 'JP_INSTALL_DESKTOP_SHORTCUT' + 'JP_INSTALL_STARTMENU_SHORTCUT'|Sort-Object -Unique) -join ';'
    RunSql "UPDATE ``Property`` SET ``Value``='$secure' WHERE ``Property``='SecureCustomProperties'"
    $seq=60
    foreach($entry in $entries){
        $n,$p=$entry
        RunSql "INSERT INTO ``Registry`` (``Registry``,``Root``,``Key``,``Name``,``Value``,``Component_``) VALUES ('CcPref$n',2,'$registryKey','$n','x[$p]','$primary')"
        # This product family is a machine-wide x64 MSI.
        RunSql "INSERT INTO ``RegLocator`` (``Signature_``,``Root``,``Key``,``Name``,``Type``) VALUES ('CcLookup$n',2,'$registryKey','$n',18)"
        $found="CCPREV"+$n.ToUpperInvariant()
        RunSql "INSERT INTO ``AppSearch`` (``Property``,``Signature_``) VALUES ('$found','CcLookup$n')"
        RunSql "INSERT INTO ``CustomAction`` (``Action``,``Type``,``Source``) VALUES ('CcUnset$n',51,'$p')"
        # After AppSearch (50), before CostInitialize (800). On a full UI install only
        # the UI sequence initializes defaults; never reverse a choice made in the dialog.
        RunSql "INSERT INTO ``InstallUISequence`` (``Action``,``Condition``,``Sequence``) VALUES ('CcUnset$n','$found = ""x""',$seq)"
        RunSql "INSERT INTO ``InstallExecuteSequence`` (``Action``,``Condition``,``Sequence``) VALUES ('CcUnset$n','UILevel < 4 AND $found = ""x""',$seq)"
        $seq++
    }
}
foreach($entry in $entries){
    $n,$p=$entry
    $null=AssertOne "SELECT ``Control`` FROM ``Control`` WHERE ``Dialog_``='ShortcutPromptDlg' AND ``Property``='$p' AND ``Type``='CheckBox'" "No native checkbox: $p"
    $c=AssertOne "SELECT ``Component`` FROM ``Component`` WHERE ``Condition``='$p'" "Missing independent shortcut condition: $p"
    $cid=$c.StringData(1)
    $null=AssertOne "SELECT ``Shortcut`` FROM ``Shortcut`` WHERE ``Component_``='$cid'" "Missing or duplicate shortcut: $p"
    $null=AssertOne "SELECT ``Registry`` FROM ``Registry`` WHERE ``Registry``='CcPref$n' AND ``Component_``='$primary' AND ``Value``='x[$p]'" "Missing remembered choice: $n"
    foreach($t in 'InstallUISequence','InstallExecuteSequence'){
        $sequence=AssertOne "SELECT ``Sequence``,``Condition`` FROM ``$t`` WHERE ``Action``='CcUnset$n'" "Missing default restore: $n"
        if($sequence.IntegerData(1) -le 50 -or $sequence.IntegerData(1) -ge 798) {throw 'Invalid default restore order'}
    }
}
$next=@(Rows "SELECT ``Dialog_``,``Argument`` FROM ``ControlEvent`` WHERE ``Control_``='Next' AND ``Event``='NewDialog'")
$start=@($next|? {$_.StringData(1) -eq 'WelcomeDlg'}|% {$_.StringData(2)})
$reachable=('ShortcutPromptDlg' -in $start)
if(!$reachable -and 'InstallDirDlg' -in $start){
    $reachable=@($next|? {$_.StringData(1) -eq 'InstallDirDlg' -and $_.StringData(2) -eq 'ShortcutPromptDlg'}).Count -eq 1
}
if(!$reachable){throw 'Shortcut chooser is unreachable'}
if(!@($next|? {$_.StringData(1) -eq 'ShortcutPromptDlg' -and $_.StringData(2) -eq 'VerifyReadyDlg'}).Count){throw 'Shortcut chooser cannot continue'}
if(!$VerifyOnly){$db.Commit()}
Write-Output 'MSI verified: same upgrade family, two reachable independent choices, one shortcut each, remembered defaults.'

