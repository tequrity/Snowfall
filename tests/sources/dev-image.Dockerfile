# The window-source tests need a few packages on top of the shared dev image (packaging/ci/debian13-dev.Dockerfile):
# xcb-randr headers (monitors on X11), xterm (plain decorated X11 windows), gjs.
# docker build -t snowfall-dev:debian13-b -f tests/sources/dev-image.Dockerfile tests/sources
FROM snowfall-dev:debian13
RUN apt-get update && apt-get install -y --no-install-recommends libxcb-randr0-dev xterm gjs \
    && rm -rf /var/lib/apt/lists/*
