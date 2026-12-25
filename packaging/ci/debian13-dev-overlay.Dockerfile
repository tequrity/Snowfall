# Additions to snowfall-dev:debian13 for the overlay engine's end-to-end tests (tests/overlay):
# Qt's own Ukrainian translations (test_settingswindow checks them) and small X11 helpers.
# docker build -t snowfall-dev:debian13-a -f packaging/ci/debian13-dev-overlay.Dockerfile packaging/ci
FROM snowfall-dev:debian13
RUN apt-get update && apt-get install -y --no-install-recommends \
      qt6-translations-l10n x11-xserver-utils procps \
    && rm -rf /var/lib/apt/lists/*
