#!/usr/bin/env bash
set -Eeuo pipefail

# Rebuild iso/live/initrd from the unpacked initrd tree.
# The archive is a zstd-compressed newc cpio initramfs.

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
INITRD_SRC="$REPO_ROOT/initrd"
INITRD_OUT="$REPO_ROOT/iso/live/initrd"

if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo $0" >&2
    exit 1
fi

for cmd in cpio zstd find; do
    command -v "$cmd" >/dev/null 2>&1 || {
        echo "Missing required command: $cmd" >&2
        exit 1
    }
done

[ -f "$INITRD_SRC/init" ] || {
    echo "Missing unpacked initrd tree: $INITRD_SRC" >&2
    exit 1
}

mkdir -p "$(dirname "$INITRD_OUT")"
tmp=$(mktemp "$REPO_ROOT/iso/live/.initrd.XXXXXX")
trap 'rm -f "$tmp"' EXIT

(
    cd "$INITRD_SRC"
    find . -print0 | cpio --null -o --format=newc
) | zstd -T0 -19 -q -f -o "$tmp"

mv -f "$tmp" "$INITRD_OUT"
echo "Packed initrd: $INITRD_OUT"
