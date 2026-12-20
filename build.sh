#!/usr/bin/env bash
set -Eeuo pipefail

# Kalumith rootfs builder.
#
# Defaults:
#   build cache: ../Kalumith-build
#   output:      ../Kalumith-build/build/rootfs
#
# Environment overrides:
#   KALUMITH_BUILD_ROOT, KALUMITH_RESOURCES, KALUMITH_ROOTFS,
#   KALUMITH_BASE_TARBALL, KALUMITH_SNAP_SEED
#
# Requires: root, network access for uncached Ubuntu packages, gcc, g++,
# make, libncurses development headers, tar, chroot, mount.

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILD_ROOT=${KALUMITH_BUILD_ROOT:-"$REPO_ROOT/../Kalumith-build"}
RESOURCES=${KALUMITH_RESOURCES:-"$BUILD_ROOT/Resources"}
ROOTFS=${KALUMITH_ROOTFS:-"$BUILD_ROOT/build/rootfs"}
BASE_TARBALL=${KALUMITH_BASE_TARBALL:-"$RESOURCES/ubuntu-base-26.04.1-base-amd64.tar.gz"}
SNAP_SEED=${KALUMITH_SNAP_SEED:-"$RESOURCES/snap-seed"}
STAGE="${ROOTFS}.build"

log() { printf '\033[1;34m==>\033[0m %s\n' "$*"; }

if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo $0" >&2
    exit 1
fi

for cmd in tar chroot mount umount mountpoint gcc g++ make; do
    command -v "$cmd" >/dev/null 2>&1 || {
        echo "Missing required host command: $cmd" >&2
        exit 1
    }
done

[ -f "$BASE_TARBALL" ] || {
    echo "Missing base tarball: $BASE_TARBALL" >&2
    echo "Set KALUMITH_BASE_TARBALL or populate the build cache." >&2
    exit 1
}
[ -f "$RESOURCES/Packages" ] || {
    echo "Missing local package index: $RESOURCES/Packages" >&2
    exit 1
}
find "$RESOURCES" -maxdepth 1 -name '*.deb' -print -quit | grep -q . || {
    echo "No .deb packages found in $RESOURCES" >&2
    exit 1
}
[ -d "$SNAP_SEED" ] || {
    echo "Missing snap seed cache: $SNAP_SEED" >&2
    exit 1
}
[ -f "$REPO_ROOT/Resources/ms-sys/ms-sys-2.8.0.tar.gz" ] || {
    echo "Missing vendored ms-sys source" >&2
    exit 1
}
[ -f "$REPO_ROOT/Resources/bcd-sys/Linux/bcd-sys.sh" ] || {
    echo "Missing vendored BCD-SYS source" >&2
    exit 1
}
[ -f "$REPO_ROOT/rootfs-overlay/etc/systemd/system/wifi.service" ] || {
    echo "Missing rootfs overlay" >&2
    exit 1
}
[ -f "$REPO_ROOT/Resources/userspace-packages.txt" ] || {
    echo "Missing package manifest" >&2
    exit 1
}

log "Building mainmenu on the host"
make -C "$REPO_ROOT/mainmenu" >/dev/null
[ -x "$REPO_ROOT/mainmenu/mainmenu" ] || {
    echo "mainmenu build failed" >&2
    exit 1
}

log "Preparing $STAGE"
rm -rf "$STAGE"
mkdir -p "$STAGE"
tar -xpf "$BASE_TARBALL" -C "$STAGE"

MOUNTS=()
cleanup() {
    set +e
    for p in "${MOUNTS[@]}"; do
        if mountpoint -q "$p"; then umount "$p"; fi
    done
    rm -f "$STAGE/etc/apt/sources.list.d/kalumith-local.list"
    rm -f "$STAGE/usr/sbin/policy-rc.d"
    rm -f "$STAGE/tmp/kalumith-packages.txt"
    if [ -d "$STAGE/etc" ]; then
        rm -f "$STAGE/etc/resolv.conf"
        ln -s ../run/systemd/resolve/stub-resolv.conf "$STAGE/etc/resolv.conf"
    fi
    return 0
}
trap cleanup EXIT

log "Mounting build environment"
mkdir -p "$STAGE/tmp/kalumith-resources"
mount --bind /dev "$STAGE/dev"; MOUNTS+=("$STAGE/dev")
mount --bind /proc "$STAGE/proc"; MOUNTS+=("$STAGE/proc")
mount --bind /sys "$STAGE/sys"; MOUNTS+=("$STAGE/sys")
mount --bind "$RESOURCES" "$STAGE/tmp/kalumith-resources"
MOUNTS+=("$STAGE/tmp/kalumith-resources")

log "Configuring chroot apt and local package source"
rm -f "$STAGE/etc/resolv.conf"
cp /etc/resolv.conf "$STAGE/etc/resolv.conf"
cat > "$STAGE/etc/apt/sources.list.d/kalumith-local.list" <<'EOF'
deb [trusted=yes] file:/tmp/kalumith-resources ./
EOF

cat > "$STAGE/usr/sbin/policy-rc.d" <<'EOF'
#!/bin/sh
exit 101
EOF
chmod 0755 "$STAGE/usr/sbin/policy-rc.d"

cp "$REPO_ROOT/Resources/userspace-packages.txt" "$STAGE/tmp/kalumith-packages.txt"

log "Installing rootfs packages"
chroot "$STAGE" /bin/bash -c '
    set -e
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    xargs -a /tmp/kalumith-packages.txt \
        apt-get install -y --no-install-recommends \
        -o Dpkg::Options::=--force-confdef \
        -o Dpkg::Options::=--force-confold
    apt-get clean
'

log "Applying rootfs overlay"
cp -a "$REPO_ROOT/rootfs-overlay/." "$STAGE/"
chmod 0755 "$STAGE/usr/local/sbin/wifi-up.sh"
install -D -m 0644 "$REPO_ROOT/mainmenu/mainmenu.service" \
    "$STAGE/etc/systemd/system/mainmenu.service"
install -D -m 0755 "$REPO_ROOT/mainmenu/mainmenu" \
    "$STAGE/usr/local/sbin/mainmenu"
ln -sfn /usr/local/sbin/mainmenu "$STAGE/usr/local/bin/mainmenu"
install -D -m 0644 "$REPO_ROOT/Lab/AGENTS.md" "$STAGE/root/AGENTS.md"
install -D -m 0644 "$REPO_ROOT/Lab/TOOLS.md" "$STAGE/root/TOOLS.md"

log "Installing BCD-SYS"
rm -rf "$STAGE/tmp/BCD-SYS-src"
cp -a "$REPO_ROOT/Resources/bcd-sys/." "$STAGE/tmp/BCD-SYS-src/"
chroot "$STAGE" /bin/bash -c 'cd /tmp/BCD-SYS-src && bash setup.sh install'
install -D -m 0644 "$REPO_ROOT/Resources/bcd-sys/LICENSE" \
    "$STAGE/usr/local/share/BCD-SYS/LICENSE"
install -D -m 0644 "$REPO_ROOT/Resources/bcd-sys/README.md" \
    "$STAGE/usr/local/share/BCD-SYS/README.md"
install -D -m 0644 "$REPO_ROOT/Resources/bcd-sys/VERSION" \
    "$STAGE/usr/local/share/BCD-SYS/VERSION"
rm -rf "$STAGE/tmp/BCD-SYS-src"

log "Installing Subiquity snap seed"
mkdir -p "$STAGE/var/lib/snapd/seed"
cp -a "$SNAP_SEED/." "$STAGE/var/lib/snapd/seed/"

log "Building and installing ms-sys"
MSYS_TMP=$(mktemp -d)
tar -xzf "$REPO_ROOT/Resources/ms-sys/ms-sys-2.8.0.tar.gz" -C "$MSYS_TMP"
make -C "$MSYS_TMP/ms-sys-2.8.0" build/bin/ms-sys >/dev/null
install -D -m 0755 "$MSYS_TMP/ms-sys-2.8.0/build/bin/ms-sys" \
    "$STAGE/usr/bin/ms-sys"
install -D -m 0644 "$MSYS_TMP/ms-sys-2.8.0/COPYING" \
    "$STAGE/usr/share/doc/ms-sys/copyright"
install -D -m 0644 "$MSYS_TMP/ms-sys-2.8.0/man/ms-sys.1" \
    "$STAGE/usr/share/man/man1/ms-sys.1"
cat > "$STAGE/usr/share/doc/ms-sys/README" <<'EOF'
ms-sys 2.8.0
Upstream: https://sourceforge.net/projects/ms-sys/files/ms-sys%20stable/2.8.0/
Source archive: ms-sys-2.8.0.tar.gz
Built during Kalumith rootfs construction; installed into /usr/bin/ms-sys.
The Ubuntu 26.04 archive does not provide a ms-sys package, so this binary is
installed outside dpkg.
EOF
rm -rf "$MSYS_TMP"

log "Cleaning rootfs temporary apt state"
rm -f "$STAGE/etc/apt/sources.list.d/kalumith-local.list"
rm -f "$STAGE/usr/sbin/policy-rc.d"
rm -f "$STAGE/tmp/kalumith-packages.txt"
rm -rf "$STAGE/var/lib/apt/lists/"*
rm -rf "$STAGE/var/cache/apt/archives/"*.deb "$STAGE/var/cache/apt/archives/partial/"*
rm -f "$STAGE/etc/resolv.conf"
ln -s ../run/systemd/resolve/stub-resolv.conf "$STAGE/etc/resolv.conf"

log "Cleaning up mounts"
for p in "${MOUNTS[@]}"; do
    if mountpoint -q "$p"; then umount "$p"; fi
done
MOUNTS=()
rmdir "$STAGE/tmp/kalumith-resources" 2>/dev/null || true

if [ -e "$ROOTFS" ]; then
    log "Preserving existing rootfs as ${ROOTFS}.old"
    rm -rf "${ROOTFS}.old"
    mv "$ROOTFS" "${ROOTFS}.old"
fi
mv "$STAGE" "$ROOTFS"

log "Rootfs ready: $ROOTFS"
du -sh "$ROOTFS"
