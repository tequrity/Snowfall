# Package builder for Debian and Ubuntu (.deb). One image per release:
#   docker build --build-arg BASE=debian:13 -t snowfall-build:debian13 -f packaging/ci/debian.Dockerfile packaging/ci
#   docker build --build-arg BASE=ubuntu:26.04 -t snowfall-build:ubuntu26.04 -f packaging/ci/debian.Dockerfile packaging/ci
# Used by `./snowfall.sh build distros` and the GitHub workflows; the build itself runs as the calling user.
ARG BASE=debian:13
FROM ${BASE}
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build git ca-certificates file pkg-config dpkg-dev fakeroot dbus \
      extra-cmake-modules kwin-dev qt6-base-dev qt6-base-private-dev qt6-declarative-dev qt6-tools-dev qt6-l10n-tools qt6-translations-l10n \
      qt6-wayland-dev qt6-wayland-private-dev liblayershellqtinterface-dev wayland-protocols libwayland-dev \
      libkf6config-dev libkf6coreaddons-dev \
      libx11-dev libxcb1-dev libxcb-ewmh-dev libxcb-icccm4-dev libxcb-shape0-dev libxcb-xfixes0-dev libxcb-randr0-dev \
    && rm -rf /var/lib/apt/lists/*
