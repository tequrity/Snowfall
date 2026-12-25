# Package builder for Arch Linux (makepkg, as a non-root user):
#   docker build -t snowfall-build:arch -f packaging/ci/arch.Dockerfile packaging/ci
ARG BASE=archlinux:base-devel
FROM ${BASE}
RUN pacman -Syu --noconfirm --needed \
      cmake ninja git file dbus \
      extra-cmake-modules kwin qt6-base qt6-declarative qt6-tools qt6-translations qt6-wayland layer-shell-qt wayland wayland-protocols \
      kconfig kcoreaddons libx11 libxcb xcb-util-wm \
    && pacman -Scc --noconfirm
