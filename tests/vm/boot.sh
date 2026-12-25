#!/bin/sh
# Boots the container's own root file system as a small QEMU guest and runs one command in it, as root, in the
# source tree. For compositors that cannot run in a plain container: Hyprland (Aquamarine) needs a DRM device for its
# buffers, which a container does not have; the guest has a virtio GPU (KMS, Mesa's software rasteriser renders).
# Runs inside snowfall-dev:hypr (packaging/ci/arch-hypr-dev.Dockerfile), never on the host.
#   tests/vm/boot.sh <work-dir> <command...>
# The guest sees / read-only and the source tree read-write at the same path; it has no network. Its output goes to
# this terminal; the exit code is the command's. Uses KVM when /dev/kvm is usable, otherwise (slow) emulation.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
work=$(realpath -m "$1")
shift
case $work in "$root"/*) ;; *) echo "FAIL: the work dir must be inside the source tree ($root)" >&2; exit 2 ;; esac
case "$root$work" in *' '*) echo "FAIL: paths with spaces cannot be passed to the guest" >&2; exit 2 ;; esac
mkdir -p "$work"
rm -f "$work/guest-rc"
# The command, quoted for the guest's shell.
{
    printf 'cd %s || exit 1\n' "$root"
    printf 'exec'
    for a in "$@"; do printf " '%s'" "$(printf '%s' "$a" | sed "s/'/'\\\\''/g")"; done
    printf '\n'
} > "$work/guest-cmd.sh"
vm=${SNOWFALL_VM_DIR:-/opt/snowfall-vm}
if [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    accel="-machine accel=kvm -cpu host"
else
    accel="-machine accel=tcg"
    echo "note: /dev/kvm not usable here: the guest runs emulated (several times slower)"
fi
# Guest console on stdout: only the command's output (the kernel is quiet, BIOS and power-off lines are dropped).
# shellcheck disable=SC2086 # $accel is a list of options
timeout "${SNOWFALL_VM_TIMEOUT:-300}" qemu-system-x86_64 $accel -m "${SNOWFALL_VM_MEMORY:-3072}" -smp "${SNOWFALL_VM_CPUS:-4}" \
    -nographic -no-reboot -vga none -device virtio-gpu-pci -nic none \
    -kernel "$vm/vmlinuz" -initrd "$vm/initramfs.img" \
    -append "root=rootfs rootfstype=9p rootflags=trans=virtio,version=9p2000.L,msize=512000,cache=loose ro console=ttyS0 quiet loglevel=1 panic=-1 init=$root/tests/vm/init.sh SNOWFALL_VM_SRC=$root SNOWFALL_VM_WORK=$work" \
    -fsdev local,id=rootfs,path=/,security_model=none,readonly=on,multidevs=remap -device virtio-9p-pci,fsdev=rootfs,mount_tag=rootfs \
    -fsdev local,id=src,path="$root",security_model=none,multidevs=remap -device virtio-9p-pci,fsdev=src,mount_tag=src \
    </dev/null | tr -d '\r' | sed -u -e 's/\x1b[c[][0-9;?]*[a-zA-Z]\{0,1\}//g' -e 's/^.*Booting from ROM\.\.//' \
        -e '/^SeaBIOS/d' -e '/^\[ *[0-9.]*\]\[ *T[0-9]*\] /d' -e '/^$/d' || true
if [ -s "$work/guest-rc" ]; then
    exit "$(cat "$work/guest-rc")"
fi
echo "FAIL: the guest did not finish (timeout or crash); see the output above"
exit 1
