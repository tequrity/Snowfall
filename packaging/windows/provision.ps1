# Snowfall build tools in the Windows VM (run by `./snowfall.sh build windows`, safe to run again).
# The installers are downloaded and checked (sha256) on the host and copied to C:\snowfall-tools\dl first.
# Everything goes to C:\snowfall-tools; nothing else in the VM is changed or removed.
# GitHub Actions (.github/workflows/windows.yml) passes its own folders: -Tools <dir> -Downloads <dir>.
param([string]$QtVersion = '6.10.3', [string]$InnoVersion = '7.1.1', [string]$Tools = 'C:\snowfall-tools',
      [string]$Downloads = '')
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$tools = $Tools
$dl = if ($Downloads) { $Downloads } else { "$tools\dl" }

$qt = "$tools\Qt\$QtVersion\msvc2022_64"
if (-not (Test-Path "$qt\bin\windeployqt.exe")) {
    Write-Output "==> Qt $QtVersion (qtbase, msvc2022_64)"
    New-Item -ItemType Directory -Force $qt | Out-Null
    tar -x -f "$dl\qtbase-$QtVersion-msvc2022_64.7z" -C $qt # tar.exe in Windows 11 reads 7z
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$qt\bin\windeployqt.exe")) { throw "Qt $QtVersion could not be unpacked" }
    # Point Qt's tools at this folder (the archive is built for another prefix).
    Set-Content -Encoding ascii "$qt\bin\qt.conf" "[Paths]`r`nPrefix=..`r`n"
}

# Qt Linguist tools (lrelease for the program's translations) and Qt's own translations (standard buttons, dialogs).
foreach ($part in @(@{ Name = 'qttools'; Check = 'bin\lrelease.exe' }, @{ Name = 'qttranslations'; Check = 'translations\qtbase_uk.qm' })) {
    if (-not (Test-Path "$qt\$($part.Check)")) {
        Write-Output "==> Qt $QtVersion ($($part.Name))"
        tar -x -f "$dl\$($part.Name)-$QtVersion-msvc2022_64.7z" -C $qt
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$qt\$($part.Check)")) { throw "Qt $QtVersion $($part.Name) could not be unpacked" }
    }
}

$inno = "$tools\inno"
if (-not (Test-Path "$inno\ISCC.exe")) {
    Write-Output "==> Inno Setup $InnoVersion"
    $p = Start-Process -Wait -PassThru "$dl\innosetup-$InnoVersion-x64.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', "/DIR=$inno", '/NOICONS'
    if ($p.ExitCode -ne 0 -or -not (Test-Path "$inno\ISCC.exe")) { throw "Inno Setup was not installed (exit $($p.ExitCode))" }
}
Write-Output "tools ready: Qt $QtVersion, Inno Setup $InnoVersion"
