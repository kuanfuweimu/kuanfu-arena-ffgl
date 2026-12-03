#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ARENA_DIR="$HOME/Documents/Resolume Arena/Extra Effects"
AVENUE_BASE="$HOME/Documents/Resolume Avenue"
AVENUE_DIR="$AVENUE_BASE/Extra Effects"

echo "=================================================="
echo "  Kuanfu FFGL Effects - macOS Installer"
echo "  Resolume Arena / Avenue (Apple Silicon + Intel)"
echo "=================================================="
echo ""

# Find all .bundle plugins alongside this script
shopt -s nullglob
BUNDLES=("$SCRIPT_DIR"/*.bundle)
if [ ${#BUNDLES[@]} -eq 0 ]; then
    echo "[ERROR] No .bundle plugins found next to this installer."
    echo "Please unzip the full package before running Install_macOS.command."
    read -n 1 -s -r -p "Press any key to close..."
    exit 1
fi

install_to_dir() {
    local target="$1"
    mkdir -p "$target"
    for b in "${BUNDLES[@]}"; do
        local name
        name="$(basename "$b")"
        echo "  -> Installing $name to: $target"
        rm -rf "$target/$name"
        cp -R "$b" "$target/$name"
        # Remove macOS download quarantine so Resolume can load the unsigned FFGL bundle
        xattr -dr com.apple.quarantine "$target/$name" 2>/dev/null || true
    done
}

install_to_dir "$ARENA_DIR"

if [ -d "$AVENUE_BASE" ]; then
    echo ""
    echo "Detected Resolume Avenue — installing there as well..."
    install_to_dir "$AVENUE_DIR"
fi

echo ""
echo "=================================================="
echo "  SUCCESS! 安装完成！"
echo "=================================================="
echo ""
echo "Installed plugins (已安装插件):"
for b in "${BUNDLES[@]}"; do
    echo "  * $(basename "$b")"
done
echo ""
echo "Next step (下一步):"
echo "  1. Restart Resolume Arena (重启 Resolume Arena)"
echo "  2. Open Effects panel and search 'KF' (在右侧 Effects 搜索 'KF')"
echo "     - KF ASCII Matrix"
echo "     - KF Halftone"
echo "     - KF Blob Track"
echo "     - KF Gradient Map"
echo ""
read -n 1 -s -r -p "Press any key to close (按任意键关闭)..."
echo ""
