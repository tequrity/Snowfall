# Upgrade from the published release, run over SSH by tests/windows/upgrade-release.sh. One phase per call.
# Files: C:\snowfall\upgrade\ (the release's setup and portable zip, this build's setup and zip).
param([Parameter(Mandatory)][string]$Phase, [Parameter(Mandatory)][string]$Version, [Parameter(Mandatory)][string]$Previous)
$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$dir = 'C:\snowfall\upgrade'
$app = "$env:LOCALAPPDATA\Programs\Snowfall"
$ini = "$env:APPDATA\Snowfall\snowfall.ini"
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6071CFEF-19EB-433C-A72B-078BCCF2187F}_is1'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
# Settings a person changed from the defaults (Language 2 = Ukrainian).
$userValues = @('Density=300', 'FlakeSize=1.6', 'FallSpeed=2', 'Theme=2', 'Language=2', 'CheckUpdates=false')
$script:failed = 0

function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Output "ok: $what" } else { Write-Output "FAIL: $what"; $script:failed++ }
}
# Installers start GUI programs: run them on the logged-in desktop (an interactive scheduled task), not in SSH.
function Interactive([string]$exe, [string]$arguments) {
    $action = New-ScheduledTaskAction -Execute $exe -Argument $arguments
    $who = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive
    Register-ScheduledTask -TaskName snowfall-upgrade -Action $action -Principal $who -Force | Out-Null
    Start-ScheduledTask -TaskName snowfall-upgrade
    Start-Sleep 2
    for ($i = 0; $i -lt 300 -and (Get-ScheduledTask -TaskName snowfall-upgrade).State -eq 'Running'; $i++) { Start-Sleep 1 }
    $result = (Get-ScheduledTaskInfo -TaskName snowfall-upgrade).LastTaskResult
    Unregister-ScheduledTask -TaskName snowfall-upgrade -Confirm:$false
    return $result
}
function InstalledVersion { (Get-ItemProperty $uninstallKey -ErrorAction SilentlyContinue).DisplayVersion }
function RunValue { (Get-ItemProperty $runKey -ErrorAction SilentlyContinue).Snowfall }
function Snow([string]$exe, [string]$arguments) { cmd /c "`"$exe`" $arguments 2>&1"; return $LASTEXITCODE }
function ValuesKept([string]$file, [string]$when) {
    $text = if (Test-Path $file) { Get-Content $file -Raw } else { '' }
    $lost = $userValues | Where-Object { $text -notmatch "(?m)^$([regex]::Escape($_))\r?$" }
    $why = if ($lost) { " (lost: $($lost -join ', '))" } else { '' }
    Check (-not $lost) "${when}: the person's settings kept in $(Split-Path -Leaf $file)$why"
}
function SeedSettings([string]$file) {
    New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null
    # Without a BOM, as the program writes it.
    [IO.File]::WriteAllText($file, "[General]`r`nConfigVersion=1`r`n" + ($userValues -join "`r`n") + "`r`nMeltRate=0`r`n")
}
function StopSnowfall {
    if (Test-Path "$app\snowfall.com") { cmd /c "`"$app\snowfall.com`" quit" 2>&1 | Out-Null }
    Start-Sleep 1
    Get-Process snowfall -ErrorAction SilentlyContinue | Stop-Process -Force
}

switch ($Phase) {
    'clean' {
        StopSnowfall
        if (Test-Path "$app\unins000.exe") { Start-Process -Wait "$app\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES' }
        if (Test-Path "$env:APPDATA\Snowfall") { Remove-Item -Recurse -Force "$env:APPDATA\Snowfall" }
        if (Test-Path "$dir\portable") { Remove-Item -Recurse -Force "$dir\portable" }
        Check (-not (Test-Path "$app\snowfall.exe")) 'clean system: Snowfall not installed'
    }
    'install-release' {
        SeedSettings $ini
        $r = Interactive "$dir\Snowfall-$Previous-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -eq 0) "published $Previous installed (exit $r)"
        Check ((InstalledVersion) -eq $Previous) "installed version $Previous ($(InstalledVersion))"
        Check ((RunValue) -like '*snowfall.exe*--background') 'Start with Windows on after the first install'
        ValuesKept $ini "install of $Previous"
    }
    'upgrade' {
        StopSnowfall
        $r = Interactive "$dir\Snowfall-$Version-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -eq 0) "upgrade $Previous -> $Version (exit $r)"
        Check ((InstalledVersion) -eq $Version) "installed version $Version ($(InstalledVersion))"
        Check ((Snow "$app\snowfall.com" '--version' | Select-Object -First 1) -like "snowfall $Version*") "snowfall --version says $Version"
        ValuesKept $ini 'upgrade'
        Check ((RunValue) -like "*$app\snowfall.exe*--background") 'Start with Windows still on and pointing to the program'
        $up = $false
        for ($i = 0; $i -lt 30 -and -not $up; $i++) { Start-Sleep 1; $up = (Snow "$app\snowfall.com" 'status' | Select-Object -Last 1) -eq 0 }
        Check $up 'snow is falling after the upgrade'
        $json = (Snow "$app\snowfall.com" 'status --json' | Select-Object -SkipLast 1) -join ''
        Check ($json -like '*"language":"uk"*') "the new version reads the person's language ($json)"
    }
    'autostart-off' {
        # The person switched "Start with Windows" off in the tray menu (it removes the Run value); an update must
        # not switch it back on.
        Remove-ItemProperty $runKey -Name Snowfall -ErrorAction SilentlyContinue
        StopSnowfall
        $r = Interactive "$dir\Snowfall-$Version-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -eq 0) "update with Start with Windows off (exit $r)"
        Check (-not (RunValue)) "the update keeps Start with Windows off (Run value: '$(RunValue)')"
    }
    'downgrade' {
        StopSnowfall
        $r = Interactive "$dir\Snowfall-$Previous-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -ne 0) "the published $Previous is refused over $Version (exit $r)"
        Check ((InstalledVersion) -eq $Version) "still $Version ($(InstalledVersion))"
        Check (Test-Path "$app\snowfall.exe") 'program still in place'
    }
    'uninstall' {
        StopSnowfall
        $r = Interactive "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES'
        Start-Sleep 3
        Check ($r -eq 0) "uninstall (exit $r)"
        Check (-not (Test-Path "$app\snowfall.exe")) 'program removed'
        ValuesKept $ini 'uninstall'
    }
    'portable' {
        # Portable update as README says: unpack the new zip and replace the folder's files, keep data\.
        $p = "$dir\portable"
        if (Test-Path $p) { Remove-Item -Recurse -Force $p }
        Expand-Archive "$dir\Snowfall-$Previous-windows-portable.zip" $p -Force
        $old = "$p\Snowfall-$Previous"
        $r = Snow "$old\snowfall.com" 'off'
        Check (Test-Path "$old\data\snowfall.ini") "portable ${Previous}: settings in data\"
        SeedSettings "$old\data\snowfall.ini"
        $appdataBefore = if (Test-Path $ini) { (Get-Item $ini).LastWriteTime } else { $null }
        Expand-Archive "$dir\Snowfall-$Version-windows-portable.zip" "$p\new" -Force
        Get-ChildItem "$p\new\Snowfall-$Version" | Copy-Item -Destination $old -Recurse -Force
        Remove-Item -Recurse -Force "$p\new"
        Check ((Snow "$old\snowfall.com" '--version' | Select-Object -First 1) -like "snowfall $Version*") "portable replaced: snowfall --version says $Version"
        ValuesKept "$old\data\snowfall.ini" 'portable replace'
        Check ((Snow "$old\snowfall.com" 'help') -join "`n" -like '*\data\snowfall.ini*') 'portable: still uses data\snowfall.ini'
        $appdataAfter = if (Test-Path $ini) { (Get-Item $ini).LastWriteTime } else { $null }
        Check ($appdataBefore -eq $appdataAfter) 'portable does not touch %APPDATA%'
        Remove-Item -Recurse -Force $p
    }
}
if ($script:failed) { exit 1 }
