# Builder of the universal AppImage: an old-enough base (Ubuntu 24.04, glibc 2.39) with Qt 6.10 from the official
# binaries, KConfig and LayerShellQt built against it, linuxdeploy + its Qt plugin. Everything pinned with sha256 in
# appimage-deps.txt. docker build -t snowfall-build:appimage -f packaging/ci/appimage.Dockerfile packaging/ci
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build git ca-certificates curl file pkg-config p7zip-full xz-utils dbus patchelf \
      libgl-dev libegl-dev libopengl-dev libglx-dev libfontconfig1-dev libfreetype-dev \
      libxkbcommon-dev libxkbcommon-x11-0 libwayland-dev libwayland-bin wayland-protocols \
      libx11-dev libx11-xcb-dev libxcb1-dev libxcb-ewmh-dev libxcb-icccm4-dev libxcb-shape0-dev libxcb-xfixes0-dev libxcb-randr0-dev \
      libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 \
      libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 libxcb-sync1 libxcb-shm0 libxcb-util1 \
      libdbus-1-3 libglib2.0-0t64 libssl3t64 libdrm2 desktop-file-utils squashfs-tools \
    && rm -rf /var/lib/apt/lists/*
COPY appimage-deps.txt appimage-deps.sh /tmp/
RUN /tmp/appimage-deps.sh /tmp/appimage-deps.txt && rm /tmp/appimage-deps.*
ENV PATH=/opt/qt/bin:$PATH CMAKE_PREFIX_PATH=/opt/qt QMAKE=/opt/qt/bin/qmake APPIMAGE_EXTRACT_AND_RUN=1
