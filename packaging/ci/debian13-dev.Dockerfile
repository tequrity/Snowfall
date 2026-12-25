# Development and test image: builds Snowfall and runs the overlay engine inside headless compositors
# (Xvfb + xfwm4, headless Sway, nested/virtual KWin, headless GNOME Shell) without touching the host desktop.
# docker build -t snowfall-dev:debian13 -f packaging/ci/debian13-dev.Dockerfile packaging/ci
FROM debian:13
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build git ca-certificates curl file pkg-config \
      extra-cmake-modules kwin-dev qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-l10n-tools \
      qt6-wayland qt6-wayland-dev qt6-wayland-private-dev liblayershellqtinterface-dev layer-shell-qt \
      libkf6config-dev libkf6coreaddons-dev libkf6windowsystem-dev \
      libx11-dev libxcb1-dev libxcb-ewmh-dev libxcb-icccm4-dev libxcb-shape0-dev libxcb-xfixes0-dev libwayland-dev \
      openssl libssl-dev \
      xvfb xauth x11-utils xdotool imagemagick xfwm4 openbox \
      sway grim swaybg foot weston xwayland \
      kwin-wayland \
      gnome-shell mutter dbus dbus-x11 gnome-session-bin \
      mesa-utils libgl1-mesa-dri libegl1 \
      python3 python3-gi python3-dbus python3-pil gir1.2-gtk-3.0 \
      dpkg-dev fakeroot rpm \
    && rm -rf /var/lib/apt/lists/*
