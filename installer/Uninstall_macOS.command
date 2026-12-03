#!/bin/bash
set -e

ARENA_DIR="$HOME/Documents/Resolume Arena/Extra Effects"
AVENUE_DIR="$HOME/Documents/Resolume Avenue/Extra Effects"
PLUGINS=("KuanfuASCII.bundle" "KuanfuHalftone.bundle" "KuanfuBlobTrack.bundle" "KuanfuGradientMap.bundle")

echo "=================================================="
echo "  Kuanfu FFGL Effects - macOS Uninstaller"
echo "=================================================="
echo ""

for dir in "$ARENA_DIR" "$AVENUE_DIR"; do
    if [ -d "$dir" ]; then
        for p in "${PLUGINS[@]}"; do
            if [ -d "$dir/$p" ]; then
                echo "  -> Removing $dir/$p"
                rm -rf "$dir/$p"
            fi
        done
    fi
done

echo ""
echo "Done! 已卸载完成。重启 Resolume Arena 后生效。"
read -n 1 -s -r -p "Press any key to close (按任意键关闭)..."
echo ""
