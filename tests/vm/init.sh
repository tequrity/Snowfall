#!/bin/sh
# PID 1 of the test guest (tests/vm/boot.sh): mounts, udev and seatd for the compositor, then the command that
# boot.sh wrote to $SNOWFALL_VM_WORK/guest-cmd.sh. Writes its exit code next to it and powers the guest off.
export PATH=/usr/local/sbin:/usr/local/bin:/usr/bin HOME=/root LANG=C.UTF-8
mount -t proc proc /proc
# boot.sh passes the source tree and the work dir on the kernel command line (the initramfs clears the environment).
for arg in $(cat /proc/cmdline); do
    case $arg in SNOWFALL_VM_SRC=* | SNOWFALL_VM_WORK=*) export "$arg" ;; esac
done
mount -t sysfs sys /sys
mount -t devtmpfs dev /dev
mkdir -p /dev/pts /dev/shm
mount -t devpts devpts /dev/pts
mount -t tmpfs tmpfs /dev/shm
mount -t tmpfs tmpfs /tmp
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /var/tmp
mount -t tmpfs tmpfs /root
mount -t 9p -o trans=virtio,version=9p2000.L,msize=512000 src "$SNOWFALL_VM_SRC"
exec </dev/null >/dev/console 2>&1
/usr/lib/systemd/systemd-udevd --daemon >/dev/null 2>&1
udevadm trigger >/dev/null 2>&1
udevadm settle --timeout=10 >/dev/null 2>&1
# Compositors get the DRM device through libseat from seatd (no logind in the guest).
seatd -g root -l error >/tmp/seatd.log 2>&1 &
export LIBSEAT_BACKEND=seatd XDG_RUNTIME_DIR=/run/user/0
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
for _ in $(seq 50); do [ -S /run/seatd.sock ] && break; sleep 0.1; done
sh "$SNOWFALL_VM_WORK/guest-cmd.sh"
echo $? > "$SNOWFALL_VM_WORK/guest-rc"
sync
poweroff -f -f 2>/dev/null # reboot(2) at once, without a service manager
echo o > /proc/sysrq-trigger
sleep 10
