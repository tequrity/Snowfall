# Snowfall for Fedora and openSUSE. Built by `./snowfall.sh build distros` (packaging/ci/{fedora,tumbleweed}.Dockerfile):
#   rpmbuild -bb --define "snowfall_version X.Y.Z" --define "snowfall_dist .fc45" [--without effect] snowfall.spec
# No KWin pin and no KWin dependency: the package installs on any desktop; the effect loads only into the KWin it was
# built for, otherwise the app uses its overlay engine.
%bcond_without effect
%global debug_package %{nil}
# No %changelog here (CHANGELOG.md is the history): take the build time instead of a changelog date.
%global source_date_epoch_from_changelog 0
# KWin brings the libraries the effect needs when it loads it; requiring them would install KWin on every desktop.
%global __requires_exclude_from ^%{_libdir}/qt6/plugins/kwin/.*$
%global __provides_exclude_from ^%{_libdir}/qt6/plugins/.*$

Name:           snowfall
Version:        %{?snowfall_version}%{!?snowfall_version:0}
Release:        1%{?snowfall_dist}%{!?snowfall_dist:%{?dist}}
Summary:        Snow on the desktop that piles up on windows
License:        MIT
URL:            https://github.com/tequrity/Snowfall
Source0:        https://github.com/tequrity/Snowfall/archive/refs/tags/v%{version}.tar.gz#/snowfall-%{version}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  cmake >= 3.25
%if 0%{?suse_version}
BuildRequires:  ninja
BuildRequires:  kf6-extra-cmake-modules
BuildRequires:  dbus-1
%else
BuildRequires:  ninja-build
BuildRequires:  extra-cmake-modules
BuildRequires:  dbus-daemon
%endif
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  cmake(Qt6LinguistTools)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(Qt6Qml)
BuildRequires:  cmake(LayerShellQt)
BuildRequires:  pkgconfig(xcb)
BuildRequires:  pkgconfig(xcb-randr)
BuildRequires:  pkgconfig(wayland-client)
%if %{with effect}
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KWin)
%endif

%if %{with effect}
Enhances:       kwin-libs
%endif
# The overlay engine on Wayland desktops needs Qt's Wayland plugins (loaded at run time, so not auto-detected): the
# platform plugin and the wayland-egl buffer integration (OpenGL). Without them no snow is drawn on a Wayland desktop
# without the KWin effect, which is every rpm desktop, so Requires: openSUSE images and many installs skip
# Recommends (solver.onlyRequires), and tests/package found exactly that on Tumbleweed.
%if 0%{?suse_version}
Requires:       qt6-wayland
%else
Requires:       qt6-qtwayland
%endif
Suggests:       plasma-workspace

%description
Snowflakes fall over the desktop, settle into drifts on window tops and on the
panel, and are shaken off when a window is moved briskly. On KDE Plasma a KWin
effect draws the snow; on other desktops a transparent overlay does. Includes a
settings app (English and Ukrainian) and a Plasma panel button.

%prep
%autosetup -n Snowfall-%{version}

%build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=%{_prefix} \
  -DSNOWFALL_BUILD_EFFECT=%{?with_effect:ON}%{!?with_effect:OFF}
cmake --build build %{?_smp_mflags}

%install
DESTDIR=%{buildroot} cmake --install build --strip
# The file list follows whatever the build installs; directories of our own are owned so removal leaves nothing.
(cd %{buildroot} && find . \( -type f -o -type l \) | sed 's|^\.||' && \
  find . -type d -path '*snowfall*' | sed 's|^\.|%%dir |') > %{_builddir}/snowfall-files.list

%check
ctest --test-dir build --output-on-failure

%files -f %{_builddir}/snowfall-files.list
%license LICENSE
%doc CHANGELOG.md
