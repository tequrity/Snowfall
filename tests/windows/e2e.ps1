# Windows end-to-end checks, run over SSH by tests/windows/e2e.sh. One phase per call.
param([Parameter(Mandatory)][string]$Phase, [string]$Version)
$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$e2e = 'C:\snowfall\e2e'
$out = 'C:\snowfall\out'
$app = "$env:LOCALAPPDATA\Programs\Snowfall"
$ini = "$env:APPDATA\Snowfall\snowfall.ini"
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6071CFEF-19EB-433C-A72B-078BCCF2187F}_is1'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$script:failed = 0

function Check([bool]$ok, [string]$what) {
    if ($ok) { Write-Output "ok: $what" } else { Write-Output "FAIL: $what"; $script:failed++ }
}
# GUI programs must run on the logged-in desktop, not in the SSH session: an interactive scheduled task.
function Interactive([string]$exe, [string]$arguments, [switch]$NoWait) {
    $action = New-ScheduledTaskAction -Execute $exe -Argument $arguments
    $who = New-ScheduledTaskPrincipal -UserId $env:USERNAME -LogonType Interactive
    Register-ScheduledTask -TaskName snowfall-e2e -Action $action -Principal $who -Force | Out-Null
    Start-ScheduledTask -TaskName snowfall-e2e
    if ($NoWait) { Start-Sleep 2; return 0 }
    Start-Sleep 2
    for ($i = 0; $i -lt 300 -and (Get-ScheduledTask -TaskName snowfall-e2e).State -eq 'Running'; $i++) { Start-Sleep 1 }
    $result = (Get-ScheduledTaskInfo -TaskName snowfall-e2e).LastTaskResult
    Unregister-ScheduledTask -TaskName snowfall-e2e -Confirm:$false
    return $result
}
function InstalledVersion { (Get-ItemProperty $uninstallKey -ErrorAction SilentlyContinue).DisplayVersion }
function UserPath { [Environment]::GetEnvironmentVariable('Path', 'User') }
function Snow([string]$arguments) { cmd /c "`"$app\snowfall.com`" $arguments 2>&1"; return $LASTEXITCODE }
# Language in the settings file: 1 = English, 2 = Ukrainian (the CLI reads it at every start).
function SetLanguage([int]$value) {
    $text = (Get-Content $ini -Raw) -replace '(?m)^Language=.*\r?\n?', ''
    [IO.File]::WriteAllText($ini, ($text.TrimEnd() -replace '(?m)^\[General\]', "[General]`r`nLanguage=$value") + "`r`n")
}

switch ($Phase) {
    'clean' {
        if (Test-Path "$app\snowfall.com") { cmd /c "`"$app\snowfall.com`" quit" | Out-Null }
        if (Test-Path "$app\unins000.exe") { Start-Process -Wait "$app\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES' }
        Get-Process snowfall -ErrorAction SilentlyContinue | Stop-Process -Force
        foreach ($p in @("$env:APPDATA\Snowfall", $e2e)) { if (Test-Path $p) { Remove-Item -Recurse -Force $p } }
        New-Item -ItemType Directory -Force $e2e | Out-Null
        Check (-not (Test-Path $app)) 'чиста система: Снігопад не встановлено'
    }
    'install-old' {
        # An "older version" already in use, with the person's own settings: snow piles up fast for the test, and
        # only on the active window (the test window; foreign windows on the VM desktop would shield it from above).
        New-Item -ItemType Directory -Force (Split-Path $ini) | Out-Null
        # Without a BOM, as the program writes it (Set-Content -Encoding utf8 adds one in PowerShell 5).
        [IO.File]::WriteAllText($ini, "[General]`r`nConfigVersion=1`r`nDensity=500`r`nFallSpeed=2.5`r`nAccumulation=5`r`nMaxDriftHeight=40`r`nMeltRate=0`r`nShakeSensitivity=0.8`r`nAccumulateMode=2`r`n")
        $r = Interactive "$out\Snowfall-1.0.0-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -eq 0) "встановлення старої версії (код $r)"
        Check ((InstalledVersion) -eq '1.0.0') "встановлено 1.0.0 ($(InstalledVersion))"
    }
    'upgrade' {
        $before = Get-Content $ini -Raw
        $r = Interactive "$out\Snowfall-$Version-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -eq 0) "оновлення до $Version (код $r)"
        Check ((InstalledVersion) -eq $Version) "у системі версія $Version ($(InstalledVersion))"
        Check ((Get-Content $ini -Raw).Contains('Density=500')) 'налаштування людини збережено після оновлення'
        Check (Test-Path "$app\snowfall.exe") 'програма в %LOCALAPPDATA%\Programs\Snowfall'
        Check (Test-Path "$app\snowfall.com") 'консольна команда snowfall.com'
        Check (Test-Path "$app\vcruntime140.dll") 'середовище MSVC поруч із програмою'
        Check (Test-Path "$app\tls\qschannelbackend.dll") 'HTTPS для перевірки оновлень (Qt TLS, Schannel)'
        Check ((Get-ItemProperty $runKey -ErrorAction SilentlyContinue).Snowfall -like "*snowfall.exe*--background") 'автозапуск разом із Windows'
        Check ((UserPath) -like "*$app*") 'команда snowfall у PATH'
        Check (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Snowfall.lnk") 'ярлик у меню «Пуск»'
        Check ((Get-Content $ini -Raw) -match 'Language=[12]') 'інсталятор передав програмі свою мову'
        $up = $false
        for ($i = 0; $i -lt 30 -and -not $up; $i++) { Start-Sleep 1; $up = (Snow 'status' | Select-Object -Last 1) -eq 0 }
        Check $up 'після встановлення сніг іде (snowfall status = 0)'
    }
    'desktop' {
        Interactive 'powershell.exe' "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\snowfall\src\tests\windows\desktop-check.ps1 -Cli `"$app\snowfall.com`" -Out $e2e" -NoWait | Out-Null
        Write-Output 'started'
    }
    'desktop-result' {
        $before = Get-Content "$e2e\stats-before.json" -Raw | ConvertFrom-Json
        $after = Get-Content "$e2e\stats-after.json" -Raw | ConvertFrom-Json
        Write-Output ("renderer={0} fps={1:N0} flakes={2} loose={3} test window active={4}" -f $before.renderer, $before.fps, $before.flakes, $before.loose, (Get-Content "$e2e\foreground.txt" -ErrorAction SilentlyContinue))
        $w0 = $before.windows | Where-Object caption -eq 'Snowfall e2e'
        $w1 = $after.windows | Where-Object caption -eq 'Snowfall e2e'
        $v0 = if ($w0) { $w0.volume } else { 0 }
        $v1 = if ($w1) { $w1.volume } else { 0 }
        Check ($before.flakes -gt 100) "сніжинки падають ($($before.flakes))"
        Check ($v0 -gt 500) ("на вікні лежить замет (об'єм {0:N0})" -f $v0)
        Check ($v1 -lt $v0 * 0.5) ("після струшування снігу менше ({0:N0} → {1:N0})" -f $v0, $v1)
        Check ($before.groundVolume -gt 0) ("сніг лягає на панель задач ({0:N0})" -f $before.groundVolume)
        Check ($before.screens -ge 1) 'монітор знайдено'
    }
    'cli' {
        Check ((Snow '--version' | Select-Object -First 1) -like "snowfall $Version*") 'snowfall --version'
        SetLanguage 1
        $r = Snow 'off'; Check ($r[-1] -eq 0) 'snowfall off'
        $r = Snow 'status'; Check ($r[-1] -eq 1 -and ($r -join ' ') -like '*off*') 'англійською: status після off — off, код 1'
        $r = Snow 'help'; Check (($r -join "`n") -like '*Usage:*') 'англійською: help'
        SetLanguage 2
        $r = Snow 'status'; Check ($r[-1] -eq 1 -and ($r -join ' ') -like '*вимкнено*') 'українською: status після off — вимкнено, код 1'
        $r = Snow 'on'; Check ($r[-1] -eq 0) 'snowfall on'
        $r = Snow 'status'; Check ($r[-1] -eq 0 -and ($r -join ' ') -like '*йде*') 'українською: status після on — йде, код 0'
        $r = Snow 'help'; Check (($r -join "`n") -like '*Використання:*') 'українською: help'
        $r = Snow 'status --json'; Check (($r -join '') -like '*"snowing":true*' -and ($r -join '') -like '*"language":"uk"*') 'status --json'
        SetLanguage 1
        $r = Snow 'dance'; Check ($r[-1] -eq 64) 'невідома команда: код 64'
        $r = Snow 'help'; Check (($r -join "`n") -like '*snowfall.ini*') 'help показує, де налаштування'
        Check ((Get-Content $ini -Raw) -match 'Enabled=true') 'вмикання запам''ятовується'
    }
    'fireflies' {
        # The fireflies style: yellow-green glowing lights that fly and never land (the host screenshots them).
        Copy-Item $ini "$e2e\snowfall.ini.before-fireflies" -Force
        $fx = "Density=150`r`nFlakeSize=1.6`r`nFlakeColor=#C6FF3D`r`nBrightness=1.3`r`nGlow=0.7`r`nPulseDepth=0.4`r`nPulseSpeed=0.25`r`nMotion=1"
        $text = (Get-Content $ini -Raw) -replace '(?m)^(Density|FlakeSize|FlakeColor|Brightness|Glow|PulseDepth|PulseSpeed|Motion)=.*\r?\n?', ''
        [IO.File]::WriteAllText($ini, ($text.TrimEnd() -replace '(?m)^\[General\]', "[General]`r`n$fx") + "`r`n")
        $r = Snow 'restart'; Check ($r[-1] -eq 0) 'snowfall restart зі світлячками'
        Start-Sleep 3
        $s = (Snow 'stats') | Select-Object -SkipLast 1 | Out-String | ConvertFrom-Json
        Set-Content "$e2e\fireflies-ground.txt" ($s.groundVolume + $s.driftVolume)
        Start-Sleep 6
    }
    'fireflies-result' {
        $s = (Snow 'stats') | Select-Object -SkipLast 1 | Out-String | ConvertFrom-Json
        $before = [double](Get-Content "$e2e\fireflies-ground.txt")
        $now = $s.groundVolume + $s.driftVolume
        Check ($s.flakes -gt 50) "світлячки в повітрі ($($s.flakes))"
        Check ($now -le $before + 150) ("світлячки ніде не сідають (сніг на землі й вікнах {0:N0} → {1:N0})" -f $before, $now)
        Copy-Item "$e2e\snowfall.ini.before-fireflies" $ini -Force
        $r = Snow 'restart'; Check ($r[-1] -eq 0) 'snowfall restart зі звичайним снігом'
    }
    'downgrade' {
        $r = Interactive "$out\Snowfall-1.0.0-windows-setup.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
        Check ($r -ne 0) "стара версія поверх нової не ставиться (код $r)"
        Check ((InstalledVersion) -eq $Version) "лишилась версія $Version"
    }
    'uninstall' {
        $r = Interactive "$app\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES'
        Start-Sleep 3
        Check ($r -eq 0) "видалення (код $r)"
        Check (-not (Test-Path "$app\snowfall.exe")) 'програму видалено'
        Check (-not (Get-Process snowfall -ErrorAction SilentlyContinue)) 'Снігопад зупинено'
        Check (-not (Get-ItemProperty $runKey -ErrorAction SilentlyContinue).Snowfall) 'автозапуск прибрано'
        Check (-not ((UserPath) -like "*$app*")) 'PATH прибрано'
        Check (Test-Path $ini) 'налаштування людини лишились (тихе видалення їх не чіпає)'
    }
    'portable' {
        $dir = "$e2e\portable"
        Expand-Archive "$out\Snowfall-$Version-windows-portable.zip" $dir -Force
        $exe = "$dir\Snowfall-$Version\snowfall.com"
        $iniTime = (Get-Item $ini).LastWriteTime
        $r = cmd /c "`"$exe`" off 2>&1"; Check ($LASTEXITCODE -eq 0) 'портативна: snowfall off'
        Check (Test-Path "$dir\Snowfall-$Version\data\snowfall.ini") 'портативна пише налаштування в data\ поруч'
        Check ((Get-Item $ini).LastWriteTime -eq $iniTime) 'портативна не чіпає %APPDATA%'
        $help = cmd /c "`"$exe`" help 2>&1"
        Check (($help -join "`n") -like "*\data\snowfall.ini*") 'help портативної показує data\snowfall.ini'
    }
}
if ($script:failed) { exit 1 }
