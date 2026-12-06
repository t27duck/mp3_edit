# Build environment for the mp3edit AppImage.
# Ubuntu 26.04 is the oldest target (glibc 2.43), so binaries built here run on 26.04+ and Arch.
FROM ubuntu:26.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config ca-certificates wget file patchelf \
        libgl-dev libtag-dev \
        qt6-base-dev qt6-base-dev-tools qmake6 \
        qt6-qpa-plugins qt6-wayland qt6-xdgdesktopportal-platformtheme \
        qt6-image-formats-plugins \
        libxkbcommon-x11-0 libxcb-cursor0 \
    && rm -rf /var/lib/apt/lists/*

RUN mkdir -p /opt/linuxdeploy \
    && wget -q -O /opt/linuxdeploy/linuxdeploy \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
    && wget -q -O /opt/linuxdeploy/linuxdeploy-plugin-qt \
        https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage \
    && chmod +x /opt/linuxdeploy/*

ENV PATH=/opt/linuxdeploy:$PATH \
    APPIMAGE_EXTRACT_AND_RUN=1 \
    QMAKE=/usr/bin/qmake6
