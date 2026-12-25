# Additions to snowfall-dev:debian13 for the overlay engine's end-to-end tests (tests/overlay):
# Qt's own Ukrainian translations (test_settingswindow checks them), small X11 helpers, xcb-randr for the X11
# window source (as in tests/sources/dev-image.Dockerfile).
# docker build -t snowfall-dev:debian13-a -f packaging/ci/debian13-dev-overlay.Dockerfile packaging/ci
FROM snowfall-dev:debian13
RUN apt-get update && apt-get install -y --no-install-recommends \
      qt6-translations-l10n x11-xserver-utils procps libxcb-randr0-dev xterm gjs \
    && rm -rf /var/lib/apt/lists/*
