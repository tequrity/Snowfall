# Package builder for Fedora (.rpm):
#   docker build --build-arg BASE=fedora:45 -t snowfall-build:fedora45 -f packaging/ci/fedora.Dockerfile packaging/ci
ARG BASE=fedora:45
FROM ${BASE}
# The container image installs translations only for en_US; Qt's Ukrainian strings are built into the app.
RUN rm -f /etc/rpm/macros.image-language-conf && dnf -y install --setopt=install_weak_deps=False \
      gcc-c++ cmake ninja-build git-core file rpm-build rpmdevtools dbus-daemon \
      extra-cmake-modules kwin-devel qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel qt6-qttools-devel qt6-linguist qt6-qttranslations \
      libepoxy-devel libdrm-devel qt6-qtwayland-devel layer-shell-qt-devel wayland-devel wayland-protocols-devel \
      kf6-kconfig-devel kf6-kcoreaddons-devel \
      libX11-devel libxcb-devel xcb-util-wm-devel \
    && dnf clean all
