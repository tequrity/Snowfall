# Runs on the VM's desktop (interactive session): shows a test window, lets snow pile up on it, then shakes it.
# The host takes screenshots in between (marker files in $Out).
param([string]$Cli, [string]$Out)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$form = New-Object Windows.Forms.Form
$form.Text = 'Snowfall e2e'
$form.StartPosition = 'Manual'
$form.Location = New-Object Drawing.Point(330, 260)
$form.Size = New-Object Drawing.Size(620, 330)
$form.BackColor = [Drawing.Color]::FromArgb(40, 44, 52)
$form.Show()
$form.Activate()

function Pump([double]$seconds) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt $seconds) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 10 }
}
function WaitFor([string]$marker, [int]$max = 180) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while (-not (Test-Path "$Out\$marker") -and $sw.Elapsed.TotalSeconds -lt $max) { Pump 0.2 }
}

Pump 45 # snow piles up on the window
cmd /c "`"$Cli`" stats > `"$Out\stats-before.json`""
New-Item "$Out\ready-for-shot" -ItemType File -Force | Out-Null
WaitFor 'shot-done'

# Shake: left-right jerks like a person's: uneven in time and size. A perfectly regular rhythm can alias with a
# reduced frame rate on a starved VM (every frame sees the window at the same place) and not register at all.
$rnd = New-Object Random 7
for ($round = 0; $round -lt 3; $round++) {
    for ($i = 0; $i -lt 30; $i++) {
        $amp = $rnd.Next(80, 140)
        $dx = if ($i % 2) { $amp } else { -$amp }
        $form.Location = New-Object Drawing.Point((330 + $dx), 260)
        Pump ($rnd.Next(25, 70) / 1000)
    }
    Pump 0.5
}
$form.Location = New-Object Drawing.Point(330, 260)
Pump 2
cmd /c "`"$Cli`" stats > `"$Out\stats-after.json`""
New-Item "$Out\shaken" -ItemType File -Force | Out-Null
WaitFor 'shot2-done'
$form.Close()
