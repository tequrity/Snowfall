# Development and test image with a current Hyprland (Debian 13 does not package it). Hyprland cannot run in a
# plain container: Aquamarine needs a GBM allocator from a DRM device, and its headless backend has none (no render
# node, no KMS in a container). So the tests boot this image's own root file system as a small QEMU/KVM guest with a
# virtio GPU (KMS + Mesa's software rasteriser), see tests/vm/. Builds Snowfall too (in the container, not the guest).
#   docker build -t snowfall-dev:hypr -f packaging/ci/arch-hypr-dev.Dockerfile packaging/ci
# Packages come from the Arch Linux Archive at ARCH_SNAPSHOT, so a rebuild gets the same versions
# (Hyprland 0.57.2, Aquamarine 0.16, Qt 6.12, Mesa 26.3, kernel 7.3 at 2026/12/20).
FROM archlinux:base-devel
ARG ARCH_SNAPSHOT=2026/12/20
RUN echo "Server = https://archive.archlinux.org/repos/${ARCH_SNAPSHOT}/\$repo/os/\$arch" > /etc/pacman.d/mirrorlist \
    && pacman -Syyuu --noconfirm --needed \
      cmake ninja git file dbus pkgconf \
      extra-cmake-modules qt6-base qt6-declarative qt6-tools qt6-translations qt6-wayland layer-shell-qt \
      wayland wayland-protocols kconfig kcoreaddons libx11 libxcb xcb-util-wm \
      hyprland foot grim mesa python python-pillow procps-ng ttf-dejavu \
      linux mkinitcpio seatd qemu-system-x86 qemu-hw-display-virtio-gpu qemu-hw-display-virtio-gpu-pci \
    && pacman -Scc --noconfirm
# The guest's kernel and an initramfs that can mount a 9p root (the guest runs this image's / read-only).
RUN kver=$(ls /usr/lib/modules | head -1) && mkdir -p /opt/snowfall-vm \
    && printf 'MODULES=(virtio_pci virtio_console 9pnet_virtio 9p virtio_gpu)\nBINARIES=()\nFILES=()\nHOOKS=(base)\nCOMPRESSION=cat\n' \
       > /opt/snowfall-vm/mkinitcpio.conf \
    && mkinitcpio -c /opt/snowfall-vm/mkinitcpio.conf -k "$kver" -g /opt/snowfall-vm/initramfs.img \
    && cp "/usr/lib/modules/$kver/vmlinuz" /opt/snowfall-vm/vmlinuz && chmod 644 /opt/snowfall-vm/*
