#!/usr/bin/env bash
# Builds dist/mp3edit-<version>-x86_64.AppImage inside an Ubuntu 24.04 container.
# Uses podman if available, otherwise docker.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=mp3edit-builder

if command -v podman >/dev/null 2>&1; then
    ENGINE=podman
    USER_ARGS=(--userns=keep-id)
elif command -v docker >/dev/null 2>&1; then
    ENGINE=docker
    USER_ARGS=(--user "$(id -u):$(id -g)")
else
    echo "Neither podman nor docker is installed." >&2
    exit 1
fi

"$ENGINE" build -t "$IMAGE" -f "$ROOT/packaging/Dockerfile" "$ROOT/packaging"
"$ENGINE" run --rm "${USER_ARGS[@]}" -v "$ROOT:/src:Z" "$IMAGE" /src/packaging/build-in-container.sh
