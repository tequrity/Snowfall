# shellcheck shell=bash
# Windows virtual machine for building and testing the Windows version (sourced by snowfall.sh).
#
# Uses an existing libvirt *session* VM with OpenSSH inside (no root, nothing changes on the host system).
# Which VM: SNOWFALL_WINVM (libvirt domain name) and SNOWFALL_WINVM_DIR (folder with ssh/id_ed25519, ssh/known_hosts
# and <domain>.port), from the environment or from ~/.runtime/snowfall/winvm.env (a local file, not in git).
# Snowfall only adds its own tools to the VM (C:\snowfall-tools) and its own work folder (C:\snowfall).

# shellcheck source=/dev/null
[[ -f "$HOME/.runtime/snowfall/winvm.env" ]] && source "$HOME/.runtime/snowfall/winvm.env"
WINVM_DIR="${SNOWFALL_WINVM_DIR:-$HOME/.runtime/snowfall/winvm}"
WINVM="${SNOWFALL_WINVM:-snowfall-win}"

wvsh() { virsh -q -c qemu:///session "$@"; }
winvm_running() { [[ "$(wvsh domstate "$WINVM" 2>/dev/null)" == running ]]; }

winvm_check() {
  command -v virsh >/dev/null || die "Немає virsh (libvirt). Windows-версія збирається у віртуальній Windows: sudo apt install libvirt-clients qemu-system-x86 passt"
  wvsh dominfo "$WINVM" >/dev/null 2>&1 || die "Віртуальну Windows «$WINVM» не знайдено (qemu:///session). Вкажіть свою: SNOWFALL_WINVM=<ім'я> SNOWFALL_WINVM_DIR=<тека з ssh/ і <ім'я>.port>"
  [[ -r "$WINVM_DIR/ssh/id_ed25519" && -r "$WINVM_DIR/$WINVM.port" ]] || die "Немає SSH-ключа або порту ВМ у $WINVM_DIR"
}

winvm_ssh() {
  local port
  port=$(cat "$WINVM_DIR/$WINVM.port")
  # A busy Windows (Defender scanning fresh files) can be slow to answer: generous timeouts.
  ssh -i "$WINVM_DIR/ssh/id_ed25519" -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=accept-new \
    -o "UserKnownHostsFile=$WINVM_DIR/ssh/known_hosts" -o "HostKeyAlias=$WINVM" -o ConnectTimeout=60 -o ConnectionAttempts=3 \
    -o ServerAliveInterval=30 -p "$port" builder@127.0.0.1 "$@"
}

# The same for commands that read nothing from stdin: retried when the connection itself fails (exit 255).
winvm_run() {
  local i rc
  for i in 1 2 3; do
    winvm_ssh "$@" </dev/null && return 0
    rc=$?
    ((rc == 255)) || return $rc
    sleep 10
  done
  return 255
}

# PowerShell in the guest without quoting trouble (the SSH shell there is cmd.exe): the script goes as -EncodedCommand.
winvm_ps() {
  local enc
  # shellcheck disable=SC2016  # PowerShell variables
  enc=$(printf '$ProgressPreference="SilentlyContinue"; $ErrorActionPreference="Stop"; [Console]::OutputEncoding=[Text.Encoding]::UTF8; %s' "$1" \
    | iconv -f utf-8 -t utf-16le | base64 -w0)
  winvm_run "powershell -NoProfile -NonInteractive -EncodedCommand $enc"
}

# Run a .ps1 file from this machine in the guest: winvm_ps_file <file> [arguments]
# (copied to C:\snowfall-tools\scripts first: cmd.exe limits a command line to 8 KB).
winvm_ps_file() {
  local file=$1
  shift
  winvm_put 'C:\snowfall-tools\scripts' "$(dirname "$file")" "$(basename "$file")"
  winvm_run "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File C:\\snowfall-tools\\scripts\\$(basename "$file") $*"
}

# Long jobs run as a task inside Windows (a dropped SSH connection under load does not kill them); the host polls.
# winvm_task <guest .ps1> <arguments> -> prints the job's output, returns its exit code.
winvm_task() {
  local script=$1 args=${2:-} log='C:\snowfall\task.log' state i
  winvm_ps "New-Item -ItemType Directory -Force C:\snowfall | Out-Null; Remove-Item -Force -ErrorAction SilentlyContinue $log, C:\snowfall\task.exit
\$cmd = '& { try { & ''$script'' $args *>&1 | Out-File -Encoding utf8 $log; \$c = 0 } catch { \$_ | Out-File -Append -Encoding utf8 $log; \$c = 1 }; Set-Content C:\snowfall\task.exit \$c }'
\$a = New-ScheduledTaskAction -Execute powershell.exe -Argument (\"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \" + \$cmd)
\$p = New-ScheduledTaskPrincipal -UserId \$env:USERNAME -LogonType Interactive
Register-ScheduledTask -TaskName snowfall-job -Action \$a -Principal \$p -Force | Out-Null
Start-ScheduledTask -TaskName snowfall-job" >/dev/null
  for ((i = 0; i < 360; i++)); do # up to 60 min
    sleep 10
    state=$(winvm_run "if exist C:\\snowfall\\task.exit (type C:\\snowfall\\task.exit) else (echo running)" 2>/dev/null | tr -d '\r' | tail -1) || continue
    [[ $state == running || -z $state ]] && continue
    winvm_run "type $log" 2>/dev/null | tr -d '\r' | sed '1s/^\xEF\xBB\xBF//'
    winvm_ps "Unregister-ScheduledTask -TaskName snowfall-job -Confirm:\$false" >/dev/null 2>&1 || true
    return "$state"
  done
  echo "задача у Windows не завершилась за 60 хв" >&2
  return 1
}

# Copy files into the guest: winvm_put <guest folder> <local folder> <files…> (tar over SSH, tar.exe is in Windows 10+)
winvm_put() {
  local dest=$1 src=$2
  shift 2
  winvm_ps "New-Item -ItemType Directory -Force '$dest' | Out-Null"
  tar -c -f - -C "$src" "$@" | winvm_ssh "tar -x -f - -C $dest"
}

# Copy a guest folder's content to here: winvm_get <guest folder> <local folder>
winvm_get() {
  mkdir -p "$2"
  winvm_ssh "tar -c -f - -C $1 ." | tar -x -f - -C "$2"
}

# Start the VM if needed and wait for SSH. Prints 1 if this call started it (then winvm_down stops it again).
winvm_up() {
  if winvm_running; then echo 0; return; fi
  wvsh start "$WINVM" >/dev/null
  local t0=$SECONDS
  until winvm_ssh "echo ok" </dev/null >/dev/null 2>&1; do
    ((SECONDS - t0 < 600)) || die "ВМ $WINVM не відповіла по SSH за 10 хв"
    sleep 10
  done
  echo 1
}

winvm_down() {
  [[ ${1:-0} == 1 ]] || return 0
  wvsh shutdown "$WINVM" >/dev/null 2>&1 || true
  local i
  for ((i = 0; i < 60; i++)); do winvm_running || return 0; sleep 3; done
  wvsh destroy "$WINVM" >/dev/null 2>&1 || true
}

# Screenshot of the VM screen (to check what the snow looks like): winvm_screenshot <file.png>
winvm_screenshot() {
  local ppm
  ppm=$(mktemp --suffix=.ppm)
  wvsh screenshot "$WINVM" "$ppm" >/dev/null
  if command -v convert >/dev/null; then convert "$ppm" "$1"; rm -f "$ppm"; else mv "$ppm" "${1%.png}.ppm"; fi
}
