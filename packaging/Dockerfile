# Build environment for the mp3edit AppImage.
# Ubuntu 24.04 is the oldest target, so binaries built here run on 24.04+, 26.04 and Arch.
FROM ubuntu:24.04

ARG TAGLIB_VERSION=v2.1.1
ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config git ca-certificates wget file patchelf \
        zlib1g-dev libgl-dev \
        qt6-base-dev qt6-base-dev-tools qmake6 \
        qt6-qpa-plugins qt6-wayland qt6-xdgdesktopportal-platformtheme \
        qt6-image-formats-plugins \
        libxkbcommon-x11-0 libxcb-cursor0 \
    && rm -rf /var/lib/apt/lists/*

# TagLib 2.x is not packaged in 24.04: build it statically.
RUN git clone --depth 1 --branch "${TAGLIB_VERSION}" --recurse-submodules \
        https://github.com/taglib/taglib.git /tmp/taglib \
    && cmake -S /tmp/taglib -B /tmp/taglib/build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/opt/taglib \
        -DBUILD_SHARED_LIBS=OFF \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DBUILD_TESTING=OFF -DBUILD_EXAMPLES=OFF -DBUILD_BINDINGS=OFF \
    && cmake --build /tmp/taglib/build \
    && cmake --install /tmp/taglib/build \
    && rm -rf /tmp/taglib

RUN mkdir -p /opt/linuxdeploy \
    && wget -q -O /opt/linuxdeploy/linuxdeploy \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
    && wget -q -O /opt/linuxdeploy/linuxdeploy-plugin-qt \
        https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage \
    && chmod +x /opt/linuxdeploy/*

ENV PATH=/opt/linuxdeploy:$PATH \
    PKG_CONFIG_PATH=/opt/taglib/lib/pkgconfig:/opt/taglib/lib64/pkgconfig \
    APPIMAGE_EXTRACT_AND_RUN=1 \
    QMAKE=/usr/bin/qmake6
