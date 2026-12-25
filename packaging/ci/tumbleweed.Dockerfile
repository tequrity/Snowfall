# Package builder for openSUSE Tumbleweed (.rpm):
#   docker build -t snowfall-build:tumbleweed -f packaging/ci/tumbleweed.Dockerfile packaging/ci
ARG BASE=opensuse/tumbleweed:latest
FROM ${BASE}
RUN zypper --non-interactive install --no-recommends \
      gcc-c++ cmake ninja git-core file rpm-build dbus-1 \
      kf6-extra-cmake-modules kwin6-devel qt6-base-devel qt6-base-private-devel qt6-declarative-devel qt6-tools-linguist qt6-linguist-devel qt6-translations \
      qt6-wayland-devel qt6-wayland-private-devel layer-shell-qt6-devel wayland-devel wayland-protocols-devel \
      kf6-kconfig-devel kf6-kcoreaddons-devel \
      libX11-devel libxcb-devel xcb-util-wm-devel \
    && zypper clean --all
