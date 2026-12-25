# Build Snowfall for Windows inside the VM (run by `./snowfall.sh build windows` after the sources are copied to
# C:\snowfall\src). Produces C:\snowfall\out\Snowfall-<version>-windows-setup.exe and -windows-portable.zip.
# GitHub Actions (.github/workflows/windows.yml) passes its own folders: -Src <checkout> -Root <work dir> -Tools <dir>.
param([string]$QtVersion = '6.10.3', [switch]$SkipTests, [string]$Root = 'C:\snowfall', [string]$Src = '',
      [string]$Tools = 'C:\snowfall-tools')
# 'Continue': PowerShell 5 turns any stderr line of a native tool (a harmless warning) into a fatal error.
# Native tools are checked by their exit code (Native), cmdlets that must not fail use -ErrorAction Stop.
$ErrorActionPreference = 'Continue'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = $Root
$src = if ($Src) { $Src } else { "$root\src" }
$build = "$root\build"
$stage = "$root\stage\Snowfall"
$out = "$root\out"
$qt = "$Tools\Qt\$QtVersion\msvc2022_64"
$iscc = "$Tools\inno\ISCC.exe"
$version = (Get-Content "$src\VERSION" -Raw).Trim()

function Step($text) { Write-Output "==> $text" }
function Native($what) { if ($LASTEXITCODE -ne 0) { throw "$what failed (exit $LASTEXITCODE)" } }

# MSVC environment (cl, link, the redistributable runtime) from the VS Build Tools.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] }
}
$env:PATH = "$qt\bin;$env:PATH"

Step "Збірка $version (MSVC, Qt $QtVersion)"
cmake -S $src -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$qt" 2>&1 | Select-String -NotMatch '^-- ' | ForEach-Object { "$_" }
Native 'cmake configure'
cmake --build $build 2>&1 | Select-String -Pattern 'error|warning C4(?!996)' | ForEach-Object { "$_" }
Native 'cmake build'

if (-not $SkipTests) {
    Step 'Юніт-тести'
    Push-Location $build
    $env:QT_QPA_PLATFORM = 'offscreen'
    ctest --output-on-failure 2>&1 | ForEach-Object { "$_" }
    $code = $LASTEXITCODE
    Remove-Item Env:QT_QPA_PLATFORM
    Pop-Location
    if ($code -ne 0) { throw "tests failed" }
}

Step 'Тека програми (windeployqt)'
if (Test-Path "$root\stage") { Remove-Item -Recurse -Force "$root\stage" }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item "$build\bin\snowfall.exe" $stage -ErrorAction Stop
Copy-Item "$build\bin\snowfall-cli.exe" "$stage\snowfall.com" -ErrorAction Stop # the console twin: cmd and PowerShell find .com first
windeployqt --release --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw `
    --skip-plugin-types networkinformation,generic,sqldrivers --dir $stage "$stage\snowfall.exe" 2>&1 | Select-String -NotMatch "^(Warning: Translations|Adding |Direct dependencies|All dependencies|To be deployed|Updating |Creating )" | ForEach-Object { "$_" }
Native 'windeployqt'
# The MSVC runtime next to the program (no separate "Visual C++ Redistributable" install needed).
$crt = Get-ChildItem "$env:VCToolsRedistDir\x64" -Directory -Filter 'Microsoft.VC*.CRT' | Select-Object -First 1
Copy-Item "$($crt.FullName)\*.dll" $stage -ErrorAction Stop
Copy-Item "$src\CHANGELOG.md" $stage
Copy-Item "$src\LICENSE" "$stage\LICENSE.txt"
Copy-Item "$src\third_party\monocypher\LICENCE.md" "$stage\LICENSE-Monocypher.md"

New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -Filter 'Snowfall-*' | Remove-Item -Force

Step 'Інсталятор (Inno Setup)'
& $iscc /Q "/DAppVersion=$version" "/DSourceDir=$stage" "/O$out" "$src\packaging\windows\snowfall.iss"
Native 'ISCC'

Step 'Портативна версія (zip)'
$portable = "$root\stage\Snowfall-$version"
Copy-Item -Recurse $stage $portable
Set-Content -Encoding utf8 "$portable\portable" 'This file makes Snowfall keep its settings in the data folder next to it.'
Compress-Archive -Path $portable -DestinationPath "$out\Snowfall-$version-windows-portable.zip" -CompressionLevel Optimal -ErrorAction Stop
Remove-Item -Recurse -Force $portable

Get-ChildItem $out | ForEach-Object { '{0}  {1:N1} MB' -f $_.Name, ($_.Length / 1MB) }
Write-Output 'BUILD OK' # snowfall.sh looks for this line
