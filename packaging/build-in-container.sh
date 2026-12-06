#!/usr/bin/env bash
# Runs inside the builder container with the source tree mounted at /src.
set -euo pipefail

cd /src
export HOME=/tmp
BUILD=build-appimage
APPDIR="$BUILD/AppDir"

rm -rf "$BUILD"
cmake -S . -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DMP3EDIT_STATIC_TAGLIB=ON
cmake --build "$BUILD"
DESTDIR="$PWD/$APPDIR" cmake --install "$BUILD"

VERSION=$(sed -n 's/^project(mp3edit VERSION \([^ ]*\).*/\1/p' CMakeLists.txt)
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
export OUTPUT="dist/mp3edit-${VERSION}-x86_64.AppImage"
mkdir -p dist

# Wayland + portal file dialogs + GTK theme integration on GNOME.
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so"
export EXTRA_QT_MODULES="waylandcompositor"
export EXTRA_QT_PLUGINS="platformthemes;wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client"

linuxdeploy \
    --appdir "$APPDIR" \
    --desktop-file packaging/mp3edit.desktop \
    --icon-file packaging/mp3edit.svg \
    --plugin qt \
    --output appimage

echo "Built $OUTPUT"
