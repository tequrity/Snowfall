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
# The e2e settings collect snow only on the active window (AccumulateMode=2, see e2e.ps1 install-old): other
# windows on the shared VM desktop (a console of another job, a leftover Notepad) then neither catch the snow above
# the test window nor change what lands on it. On top, so that a window popping up does not cover its top edge.
$form.TopMost = $true
$form.Show()
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class E2eFocus {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
'@
# Windows lets a background process take the focus only right after input: a harmless Alt tap.
function Focus {
    if ([E2eFocus]::GetForegroundWindow() -eq $form.Handle) { return }
    [E2eFocus]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
    [E2eFocus]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
    [E2eFocus]::SetForegroundWindow($form.Handle) | Out-Null
    $form.Activate()
}
Focus

function Pump([double]$seconds) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.Elapsed.TotalSeconds -lt $seconds) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 10 }
}
function WaitFor([string]$marker, [int]$max = 180) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while (-not (Test-Path "$Out\$marker") -and $sw.Elapsed.TotalSeconds -lt $max) { Pump 0.2 }
}

for ($i = 0; $i -lt 45; $i++) { Focus; Pump 1 } # snow piles up on the window (keep it the active one)
Set-Content "$Out\foreground.txt" ([E2eFocus]::GetForegroundWindow() -eq $form.Handle)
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
