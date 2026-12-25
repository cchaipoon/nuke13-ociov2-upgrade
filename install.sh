#!/usr/bin/env bash
# One-command macOS & Linux installer for the Nuke OCIOv2 Upgrade Suite.
# Lets the user interactively pick which Nuke version, OCIO version, and startup mode to use.
#
# Usage:
#   ./install.sh
#   ./install.sh --nuke-dir "/Applications/Nuke13.0v2/Nuke13.0v2.app/Contents/MacOS" --yes
#   ./install.sh --autoload
#   ./install.sh --rebuild --ocio-tag latest
#   ./install.sh --uninstall

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DIST_DIR="$ROOT_DIR/dist"
DIST_BIN="$DIST_DIR/bin"
OCIO_TAG=""
NUKE_DIR=""
REBUILD=0
AUTOLOAD=0
NON_INTERACTIVE=0
UNINSTALL=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --nuke-dir)   NUKE_DIR="$2"; shift 2 ;;
        --ocio-tag)   OCIO_TAG="$2"; shift 2 ;;
        --rebuild)    REBUILD=1; shift ;;
        --autoload)   AUTOLOAD=1; shift ;;
        --yes|-y)     NON_INTERACTIVE=1; shift ;;
        --uninstall)  UNINSTALL=1; shift ;;
        -h|--help)
            echo "Usage: $0 [--nuke-dir PATH] [--ocio-tag v2.6.0|latest] [--rebuild] [--autoload] [--yes] [--uninstall]"
            exit 0
            ;;
        *) echo "Unknown option: $1"; exit 1 ;;
    esac
done

OS_NAME="$(uname -s)"
USER_NUKE_INIT="$HOME/.nuke/init.py"
MARKER="# NUKE13_OCIOV2_UPGRADE"

if [[ "$UNINSTALL" -eq 1 ]]; then
    if [[ -f "$USER_NUKE_INIT" ]]; then
        grep -v "$MARKER" "$USER_NUKE_INIT" > "${USER_NUKE_INIT}.tmp" || true
        mv "${USER_NUKE_INIT}.tmp" "$USER_NUKE_INIT"
        echo "Removed OCIOv2 hook from $USER_NUKE_INIT"
    fi
    rm -f "$HOME/Desktop/"Nuke*OCIOv2*.command \
          "$HOME/.local/share/applications/"nuke*-ociov2.desktop \
          "$ROOT_DIR/"Launch_*_OCIOv2.command \
          "$ROOT_DIR/"launch_*_ociov2.sh
    echo "Uninstall complete."
    exit 0
fi

# 1. Discover ALL installed Nuke versions and let the user pick
if [[ -z "$NUKE_DIR" ]]; then
    CANDIDATES=()
    if [[ "$OS_NAME" == "Darwin" ]]; then
        for d in /Applications/Nuke*/Nuke*.app/Contents/MacOS; do
            [[ -d "$d" ]] && CANDIDATES+=("$d")
        done
    else
        for d in /usr/local/Nuke* /opt/Nuke*; do
            [[ -d "$d" ]] && CANDIDATES+=("$d")
        done
    fi

    if [[ "${#CANDIDATES[@]}" -eq 0 ]]; then
        if [[ "$NON_INTERACTIVE" -eq 1 ]]; then
            echo "ERROR: No Nuke installation found. Pass --nuke-dir PATH."
            exit 1
        fi
        read -r -p "No Nuke installation found automatically. Enter path to Nuke folder: " NUKE_DIR
    elif [[ "$NON_INTERACTIVE" -eq 1 ]]; then
        NUKE_DIR="${CANDIDATES[0]}"
        for d in "${CANDIDATES[@]}"; do
            if [[ "$d" == *"Nuke13."* ]]; then NUKE_DIR="$d"; break; fi
        done
    else
        echo ""
        echo "=== Select Nuke Version to Upgrade with OCIOv2 ==="
        DEFAULT_IDX=1
        for i in "${!CANDIDATES[@]}"; do
            idx=$((i + 1))
            label="$(basename "${CANDIDATES[$i]}")"
            if [[ "$OS_NAME" == "Darwin" ]]; then
                label="$(basename "$(dirname "$(dirname "${CANDIDATES[$i]}")")" .app)"
            fi
            tag=""
            if [[ "$label" == Nuke13.* ]]; then
                DEFAULT_IDX=$idx
                tag=" (Recommended)"
            fi
            echo "  [$idx] $label$tag  (${CANDIDATES[$i]})"
        done
        echo "  [C] Enter custom Nuke directory"
        read -r -p "Choose Nuke version [default: $DEFAULT_IDX]: " PICK
        if [[ -z "$PICK" ]]; then
            NUKE_DIR="${CANDIDATES[$((DEFAULT_IDX - 1))]}"
        elif [[ "$PICK" == "c" || "$PICK" == "C" ]]; then
            read -r -p "Enter full path to Nuke directory: " NUKE_DIR
        elif [[ "$PICK" =~ ^[0-9]+$ ]] && (( PICK >= 1 && PICK <= ${#CANDIDATES[@]} )); then
            NUKE_DIR="${CANDIDATES[$((PICK - 1))]}"
        else
            echo "Invalid selection: $PICK"
            exit 1
        fi
    fi
fi

if [[ -z "$NUKE_DIR" || ! -d "$NUKE_DIR" ]]; then
    echo "ERROR: Nuke directory not found: $NUKE_DIR"
    exit 1
fi

if [[ "$OS_NAME" == "Darwin" ]]; then
    NUKE_VER_NAME="$(basename "$(dirname "$(dirname "$NUKE_DIR")")" .app)"
else
    NUKE_VER_NAME="$(basename "$NUKE_DIR")"
fi

NUKE_BIN=""
for cand in "$NUKE_DIR"/Nuke[0-9]*; do
    if [[ -x "$cand" && ! -d "$cand" ]]; then
        NUKE_BIN="$cand"
        break
    fi
done
if [[ -z "$NUKE_BIN" ]]; then
    echo "ERROR: Could not find Nuke executable in $NUKE_DIR"
    exit 1
fi
echo "Selected Nuke: $NUKE_VER_NAME ($NUKE_BIN)"

# 2. Startup mode picker
if [[ "$AUTOLOAD" -eq 0 && "$NON_INTERACTIVE" -eq 0 ]]; then
    echo ""
    echo "=== Select Startup Mode ==="
    echo "  [1] Dedicated launcher/shortcut only (Recommended - normal Nuke stays untouched)"
    echo "  [2] Auto-load OCIOv2 on every normal Nuke launch (~/.nuke/init.py)"
    read -r -p "Choose startup mode [default: 1]: " MODE_PICK
    [[ "$MODE_PICK" == "2" ]] && AUTOLOAD=1
fi

# 3. Build from source if platform-native plugins aren't built or --rebuild was requested
PLUGIN_EXT=".so"
[[ "$OS_NAME" == "Darwin" ]] && PLUGIN_EXT=".dylib"

if [[ "$REBUILD" -eq 1 || ! -f "$DIST_DIR/OCIOv2Display${PLUGIN_EXT}" ]]; then
    command -v cmake >/dev/null 2>&1 || { echo "ERROR: cmake is required (install via brew/apt/dnf)."; exit 1; }
    command -v git   >/dev/null 2>&1 || { echo "ERROR: git is required."; exit 1; }

    if [[ -z "$OCIO_TAG" ]]; then
        if [[ "$NON_INTERACTIVE" -eq 1 ]]; then
            OCIO_TAG="v2.6.0"
        else
            echo ""
            echo "=== Select OpenColorIO Version to Build ==="
            echo "  [1] v2.6.0 (Latest stable - ACES 2.1 / 2.0 / 1.3) [Recommended]"
            echo "  [2] v2.5.2 (ACES 2.0 / 1.3)"
            echo "  [3] latest (Query GitHub for newest release)"
            echo "  [4] Custom Git tag (e.g. v2.7.0)"
            read -r -p "Choose OpenColorIO version [default: 1]: " OCIO_PICK
            case "$OCIO_PICK" in
                2) OCIO_TAG="v2.5.2" ;;
                3) OCIO_TAG="latest" ;;
                4) read -r -p "Enter OpenColorIO Git tag (e.g. v2.7.0): " OCIO_TAG ;;
                *) OCIO_TAG="v2.6.0" ;;
            esac
        fi
    fi

    if [[ "$OCIO_TAG" == "latest" ]]; then
        echo "Querying GitHub for latest stable OpenColorIO release..."
        OCIO_TAG="$(curl -fsSL -H 'User-Agent: Nuke-OCIOv2-Installer' \
            https://api.github.com/repos/AcademySoftwareFoundation/OpenColorIO/releases/latest \
            | sed -n 's/.*"tag_name": *"\([^"]*\)".*/\1/p' | head -n 1)"
        echo "Latest OpenColorIO release: $OCIO_TAG"
    fi

    OCIO_SRC="$ROOT_DIR/deps/OpenColorIO"
    OCIO_BUILD="$ROOT_DIR/build/ocio_build"
    OCIO_INSTALL="$ROOT_DIR/build/ocio_install"
    PLUGIN_BUILD="$ROOT_DIR/build/plugins_build"

    if [[ ! -f "$OCIO_SRC/CMakeLists.txt" ]]; then
        echo "Cloning OpenColorIO ($OCIO_TAG)..."
        mkdir -p "$ROOT_DIR/deps"
        git clone --depth 1 --branch "$OCIO_TAG" https://github.com/AcademySoftwareFoundation/OpenColorIO.git "$OCIO_SRC"
    fi

    EXTRA_CXX_FLAGS=""
    if [[ "$OS_NAME" == "Linux" ]]; then
        EXTRA_CXX_FLAGS="-D_GLIBCXX_USE_CXX11_ABI=0"
    fi

    NPROC="$(getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"

    if [[ "$REBUILD" -eq 1 || ( ! -f "$OCIO_INSTALL/lib/cmake/OpenColorIO/OpenColorIOConfig.cmake" && ! -f "$OCIO_INSTALL/lib64/cmake/OpenColorIO/OpenColorIOConfig.cmake" ) ]]; then
        echo "=== Building OpenColorIO ($OCIO_TAG) ==="
        cmake -S "$OCIO_SRC" -B "$OCIO_BUILD" \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX="$OCIO_INSTALL" \
            -DCMAKE_CXX_FLAGS="$EXTRA_CXX_FLAGS" \
            -DBUILD_SHARED_LIBS=ON \
            -DOCIO_INSTALL_EXT_PACKAGES=MISSING \
            -DOCIO_BUILD_APPS=ON \
            -DOCIO_BUILD_PYTHON=OFF \
            -DOCIO_BUILD_TESTS=OFF \
            -DOCIO_BUILD_GPU_TESTS=OFF \
            -DOCIO_BUILD_DOCS=OFF \
            -DOCIO_BUILD_OPENFX=OFF \
            -DOCIO_BUILD_NUKE=OFF
        cmake --build "$OCIO_BUILD" --parallel "$NPROC"
        cmake --install "$OCIO_BUILD"
    fi

    echo "=== Building $NUKE_VER_NAME OCIOv2 NDK Plugins ==="
    cmake -S "$ROOT_DIR" -B "$PLUGIN_BUILD" \
        -DCMAKE_BUILD_TYPE=Release \
        -DNUKE_INSTALL_DIR="$NUKE_DIR" \
        -DOCIO_INSTALL_DIR="$OCIO_INSTALL" \
        -DDIST_DIR="$DIST_DIR"
    cmake --build "$PLUGIN_BUILD" --parallel "$NPROC"

    echo "=== Staging OpenColorIO Runtime & CLI Tools ==="
    mkdir -p "$DIST_DIR" "$DIST_BIN"
    for libdir in "$OCIO_INSTALL/lib" "$OCIO_INSTALL/lib64"; do
        if [[ -d "$libdir" ]]; then
            cp -a "$libdir"/libOpenColorIO* "$DIST_DIR/" 2>/dev/null || true
        fi
    done
    if [[ -d "$OCIO_INSTALL/bin" ]]; then
        cp -a "$OCIO_INSTALL/bin/"* "$DIST_BIN/" 2>/dev/null || true
    fi
fi

# 4. Stage Python integration
mkdir -p "$DIST_DIR"
cp -f "$ROOT_DIR/python/init.py" "$DIST_DIR/"
cp -f "$ROOT_DIR/python/menu.py" "$DIST_DIR/"
rm -rf "$DIST_DIR/ocionuke_v2"
cp -a "$ROOT_DIR/python/ocionuke_v2" "$DIST_DIR/"

# 5. Create version-specific OS-native launcher & shortcut
SAFE_NAME="$(echo "$NUKE_VER_NAME" | tr -c 'A-Za-z0-9._-' '_')"
if [[ "$OS_NAME" == "Darwin" ]]; then
    LAUNCHER="$ROOT_DIR/Launch_${SAFE_NAME}_OCIOv2.command"
    cat > "$LAUNCHER" <<EOF
#!/usr/bin/env bash
DIST_DIR="$DIST_DIR"
export NUKE_PATH="\$DIST_DIR:\${NUKE_PATH:-}"
export DYLD_LIBRARY_PATH="\$DIST_DIR:\${DYLD_LIBRARY_PATH:-}"
export PATH="\$DIST_DIR:\$DIST_DIR/bin:\$PATH"
exec "$NUKE_BIN" "\$@"
EOF
    chmod +x "$LAUNCHER"
    if [[ -d "$HOME/Desktop" ]]; then
        cp -f "$LAUNCHER" "$HOME/Desktop/${NUKE_VER_NAME} (OCIOv2).command"
        chmod +x "$HOME/Desktop/${NUKE_VER_NAME} (OCIOv2).command"
        echo "Created macOS Desktop launcher: $HOME/Desktop/${NUKE_VER_NAME} (OCIOv2).command"
    fi
else
    LAUNCHER="$ROOT_DIR/launch_${SAFE_NAME}_ociov2.sh"
    cat > "$LAUNCHER" <<EOF
#!/usr/bin/env bash
DIST_DIR="$DIST_DIR"
export NUKE_PATH="\$DIST_DIR:\${NUKE_PATH:-}"
export LD_LIBRARY_PATH="\$DIST_DIR:\${LD_LIBRARY_PATH:-}"
export PATH="\$DIST_DIR:\$DIST_DIR/bin:\$PATH"
exec "$NUKE_BIN" "\$@"
EOF
    chmod +x "$LAUNCHER"
    mkdir -p "$HOME/.local/share/applications"
    DESKTOP_ID="$(echo "$SAFE_NAME" | tr '[:upper:]' '[:lower:]')-ociov2.desktop"
    cat > "$HOME/.local/share/applications/$DESKTOP_ID" <<EOF
[Desktop Entry]
Type=Application
Name=${NUKE_VER_NAME} (OCIOv2)
Comment=Launch ${NUKE_VER_NAME} with OpenColorIO v2 (Nuke 17-aligned)
Exec=$LAUNCHER %F
Terminal=false
Categories=Graphics;AudioVideo;
EOF
    echo "Created Linux desktop entry: $HOME/.local/share/applications/$DESKTOP_ID"
fi

# 6. Optional auto-load hook into ~/.nuke/init.py
if [[ "$AUTOLOAD" -eq 1 ]]; then
    mkdir -p "$HOME/.nuke"
    touch "$USER_NUKE_INIT"
    grep -v "$MARKER" "$USER_NUKE_INIT" > "${USER_NUKE_INIT}.tmp" || true
    mv "${USER_NUKE_INIT}.tmp" "$USER_NUKE_INIT"
    echo "import nuke; nuke.pluginAddPath(r'$DIST_DIR')  $MARKER" >> "$USER_NUKE_INIT"
    echo "Installed OCIOv2 auto-load hook into $USER_NUKE_INIT"
fi

echo ""
echo "Installation complete for $NUKE_VER_NAME!"
echo "  - Launch with OCIOv2: $LAUNCHER"
if [[ "$AUTOLOAD" -eq 0 ]]; then
    echo "  - Normal $NUKE_VER_NAME launches stay untouched (legacy mode)."
fi
