#!/usr/bin/env bash
# Future-proof OpenColorIO upgrader for macOS & Linux.
# Usage:
#   ./scripts/upgrade_ocio.sh --tag latest
#   ./scripts/upgrade_ocio.sh --tag v2.7.0

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OCIO_SRC="$ROOT_DIR/deps/OpenColorIO"
TAG="latest"
NUKE_DIR=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --tag)      TAG="$2"; shift 2 ;;
        --nuke-dir) NUKE_DIR="$2"; shift 2 ;;
        *) echo "Unknown option: $1"; exit 1 ;;
    esac
done

if [[ "$TAG" == "latest" ]]; then
    echo "Querying GitHub for latest stable OpenColorIO release..."
    TAG="$(curl -fsSL -H 'User-Agent: Nuke13-OCIOv2-Upgrader' \
        https://api.github.com/repos/AcademySoftwareFoundation/OpenColorIO/releases/latest \
        | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n 1)"
    echo "Latest OpenColorIO release: $TAG"
fi

if [[ ! -d "$OCIO_SRC/.git" ]]; then
    mkdir -p "$(dirname "$OCIO_SRC")"
    git clone --depth 1 --branch "$TAG" https://github.com/AcademySoftwareFoundation/OpenColorIO.git "$OCIO_SRC"
else
    git -C "$OCIO_SRC" fetch --depth 1 origin "refs/tags/${TAG}:refs/tags/${TAG}"
    git -C "$OCIO_SRC" checkout --force "tags/$TAG"
fi

rm -rf "$ROOT_DIR/build/ocio_build" "$ROOT_DIR/build/ocio_install" "$ROOT_DIR/build/plugins_build"

if [[ -n "$NUKE_DIR" ]]; then
    "$ROOT_DIR/install.sh" --nuke-dir "$NUKE_DIR" --ocio-tag "$TAG" --rebuild
else
    "$ROOT_DIR/install.sh" --ocio-tag "$TAG" --rebuild
fi

echo "Successfully upgraded Nuke 13 OCIOv2 suite to OpenColorIO $TAG!"
