#!/usr/bin/env bash
set -Eeuo pipefail

# Zoncise rootfs builder.
#
# Defaults:
#   build cache: ../Zoncise-build
#   output:      ../Zoncise-build/build/rootfs
#
# Environment overrides:
#   ZONCISE_BUILD_ROOT, ZONCISE_RESOURCES, ZONCISE_ROOTFS,
#   ZONCISE_BASE_TARBALL, ZONCISE_BASE_URL, ZONCISE_SNAP_SEED
#
# The Ubuntu base tarball, Ubuntu packages, and Subiquity snap seed are
# downloaded on demand when missing. Requires: root, network access, snap,
# curl, gcc, g++, make, libncurses and libssl development headers, tar,
# chroot, mount.

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILD_ROOT=${ZONCISE_BUILD_ROOT:-"$REPO_ROOT/../Zoncise-build"}
RESOURCES=${ZONCISE_RESOURCES:-"$BUILD_ROOT/Resources"}
ROOTFS=${ZONCISE_ROOTFS:-"$BUILD_ROOT/build/rootfs"}
BASE_TARBALL=${ZONCISE_BASE_TARBALL:-"$RESOURCES/ubuntu-base-26.04.1-base-amd64.tar.gz"}
BASE_URL=${ZONCISE_BASE_URL:-"https://cdimage.ubuntu.com/ubuntu-base/releases/26.04/release/ubuntu-base-26.04.1-base-amd64.tar.gz"}
BASE_SHA256="a496a960472ce474a59590b8987d3a1135d3cbef1991f3b1abe8cacfea8bf85a"
SNAP_SEED=${ZONCISE_SNAP_SEED:-"$RESOURCES/snap-seed"}
SNAPD_REV=28332
CORE24_REV=2322
SUBIQUITY_REV=7403
STAGE="${ROOTFS}.build"

log() { printf '\033[1;34m==>\033[0m %s\n' "$*"; }

if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo $0" >&2
    exit 1
fi

for cmd in tar chroot mount umount mountpoint gcc g++ make curl sha256sum; do
    command -v "$cmd" >/dev/null 2>&1 || {
        echo "Missing required host command: $cmd" >&2
        exit 1
    }
done

for f in \
    "$REPO_ROOT/Resources/ms-sys/ms-sys-2.8.0.tar.gz" \
    "$REPO_ROOT/Resources/bcd-sys/Linux/bcd-sys.sh" \
    "$REPO_ROOT/Resources/userspace-packages.txt" \
    "$REPO_ROOT/mainmenu/mainmenu-console.service" \
    "$REPO_ROOT/third-party/LxgwBright-Code/OFL.txt" \
    "$REPO_ROOT/third-party/LxgwBright-Code/SHA256SUMS" \
    "$REPO_ROOT/third-party/README.md" \
    "$REPO_ROOT/rootfs-overlay/etc/kmscon/kmscon.conf" \
    "$REPO_ROOT/rootfs-overlay/etc/systemd/system/kmsconvt@.service.d/10-zoncise-hidpi.conf" \
    "$REPO_ROOT/rootfs-overlay/usr/local/sbin/kmscon-dpi-update" \
    "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/Makefile" \
    "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/LICENSE" \
    "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/main.cpp" \
    "$REPO_ROOT/rootfs-overlay/etc/environment" \
    "$REPO_ROOT/rootfs-overlay/etc/profile.d/10-zoncise-harness.sh" \
    "$REPO_ROOT/rootfs-overlay/etc/systemd/system/wifi.service"; do
    [ -f "$f" ] || {
        echo "Missing required repository file: $f" >&2
        exit 1
    }
done

ensure_base() {
    if [ -f "$BASE_TARBALL" ] && \
       printf '%s  %s\n' "$BASE_SHA256" "$BASE_TARBALL" | sha256sum -c - >/dev/null 2>&1; then
        return
    fi
    log "Downloading Ubuntu base rootfs"
    mkdir -p "$(dirname "$BASE_TARBALL")"
    local part="${BASE_TARBALL}.part"
    rm -f "$part"
    curl -fL --retry 3 --retry-delay 2 -o "$part" "$BASE_URL"
    printf '%s  %s\n' "$BASE_SHA256" "$part" | sha256sum -c -
    mv -f "$part" "$BASE_TARBALL"
}

ensure_snap_seed() {
    if [ -f "$SNAP_SEED/seed.yaml" ] && \
       find "$SNAP_SEED/snaps" -maxdepth 1 -name '*.snap' -print -quit 2>/dev/null | grep -q .; then
        return
    fi
    command -v snap >/dev/null 2>&1 || {
        echo "snap is required to download the Subiquity seed" >&2
        exit 1
    }
    log "Downloading Subiquity snap seed"
    rm -rf "$SNAP_SEED"
    mkdir -p "$SNAP_SEED/snaps" "$SNAP_SEED/assertions"
    local tmp
    tmp=$(mktemp -d)
    snap download --revision="$SNAPD_REV" --target-directory="$tmp" snapd
    snap download --revision="$CORE24_REV" --target-directory="$tmp" core24
    snap download --revision="$SUBIQUITY_REV" --target-directory="$tmp" subiquity
    mv "$tmp"/*.snap "$SNAP_SEED/snaps/"
    mv "$tmp"/*.assert "$SNAP_SEED/assertions/"

    local model key
    model="$tmp/generic-classic.model"
    snap known --remote model series=16 model=generic-classic brand-id=generic > "$model"
    key=$(sed -n 's/^sign-key-sha3-384: //p' "$model")
    snap known --remote account-key public-key-sha3-384="$key" \
        > "$SNAP_SEED/assertions/account-key"
    snap known --remote account account-id=generic \
        > "$SNAP_SEED/assertions/account"
    cp "$model" "$SNAP_SEED/assertions/model"
    cat > "$SNAP_SEED/seed.yaml" <<EOF
snaps:
  -
    name: snapd
    channel: stable
    file: snapd_${SNAPD_REV}.snap
  -
    name: core24
    channel: stable
    file: core24_${CORE24_REV}.snap
  -
    name: subiquity
    channel: 26.04/stable
    classic: true
    file: subiquity_${SUBIQUITY_REV}.snap
EOF
    snap debug validate-seed "$SNAP_SEED/seed.yaml" >/dev/null 2>&1 || true
    rm -rf "$tmp"
}

ensure_base
ensure_snap_seed

log "Verifying LXGW Bright Code font files"
(cd "$REPO_ROOT/third-party/LxgwBright-Code" && sha256sum -c SHA256SUMS >/dev/null)

log "Building mainmenu on the host"
make -C "$REPO_ROOT/mainmenu" >/dev/null
[ -x "$REPO_ROOT/mainmenu/mainmenu" ] || {
    echo "mainmenu build failed" >&2
    exit 1
}

log "Building Zoncise harness on the host"
make -C "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project" >/dev/null
[ -x "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/build/main" ] || {
    echo "Zoncise harness build failed" >&2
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
    rm -f "$STAGE/etc/apt/sources.list.d/zoncise-local.list"
    rm -f "$STAGE/usr/sbin/policy-rc.d"
    rm -f "$STAGE/tmp/zoncise-packages.txt"
    if [ -d "$STAGE/etc" ]; then
        rm -f "$STAGE/etc/resolv.conf"
        ln -s ../run/systemd/resolve/stub-resolv.conf "$STAGE/etc/resolv.conf"
    fi
    return 0
}
trap cleanup EXIT

log "Mounting build environment"
mount --bind /dev "$STAGE/dev"; MOUNTS+=("$STAGE/dev")
mount --bind /proc "$STAGE/proc"; MOUNTS+=("$STAGE/proc")
mount --bind /sys "$STAGE/sys"; MOUNTS+=("$STAGE/sys")

log "Configuring chroot apt"
rm -f "$STAGE/etc/resolv.conf"
cp /etc/resolv.conf "$STAGE/etc/resolv.conf"
cat > "$STAGE/usr/sbin/policy-rc.d" <<'EOF'
#!/bin/sh
exit 101
EOF
chmod 0755 "$STAGE/usr/sbin/policy-rc.d"
cp "$REPO_ROOT/Resources/userspace-packages.txt" "$STAGE/tmp/zoncise-packages.txt"

log "Installing rootfs packages"
chroot "$STAGE" /bin/bash -c '
    set -e
    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    xargs -a /tmp/zoncise-packages.txt \
        apt-get install -y --no-install-recommends \
        -o Dpkg::Options::=--force-confdef \
        -o Dpkg::Options::=--force-confold
    apt-get clean
'

[ -x "$STAGE/usr/bin/kmscon" ] || {
    echo "kmscon package did not install /usr/bin/kmscon" >&2
    exit 1
}

# The kmscon package enables kmsconvt@tty1 during postinst. tty1 is owned by
# mainmenu.service, which starts kmscon itself, so only keep kmscon for VTs
# that systemd starts on demand.
rm -f "$STAGE/etc/systemd/system/getty.target.wants/kmsconvt@tty1.service"

log "Applying rootfs overlay"
cp -a "$REPO_ROOT/rootfs-overlay/." "$STAGE/"
chmod 0755 "$STAGE/usr/local/sbin/wifi-up.sh" \
    "$STAGE/usr/local/sbin/kmscon-dpi-update"
install -D -m 0644 "$REPO_ROOT/mainmenu/mainmenu.service" \
    "$STAGE/etc/systemd/system/mainmenu.service"
install -D -m 0644 "$REPO_ROOT/mainmenu/mainmenu-console.service" \
    "$STAGE/etc/systemd/system/mainmenu-console.service"
install -D -m 0755 "$REPO_ROOT/mainmenu/mainmenu" \
    "$STAGE/usr/local/sbin/mainmenu"
ln -sfn /usr/local/sbin/mainmenu "$STAGE/usr/local/bin/mainmenu"
install -D -m 0644 "$REPO_ROOT/Lab/AGENTS.md" "$STAGE/root/AGENTS.md"
install -D -m 0644 "$REPO_ROOT/Lab/TOOLS.md" "$STAGE/root/TOOLS.md"

log "Installing Zoncise harness"
install -D -m 0755 \
    "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/build/main" \
    "$STAGE/opt/zoncise/harness/main"
install -D -m 0644 \
    "$REPO_ROOT/Zoncise-Agent-Runtime/Zoncise-Project/LICENSE" \
    "$STAGE/opt/zoncise/harness/LICENSE"

log "Installing LXGW Bright Code font"
FONT_DIR="$STAGE/usr/share/fonts/truetype/lxgw-bright-code"
install -d -m 0755 "$FONT_DIR"
install -m 0644 \
    "$REPO_ROOT/third-party/LxgwBright-Code/LxgwBrightCode/"*.ttf \
    "$FONT_DIR/"
install -D -m 0644 "$REPO_ROOT/third-party/LxgwBright-Code/OFL.txt" \
    "$STAGE/usr/share/doc/lxgw-bright-code/copyright"
install -D -m 0644 "$REPO_ROOT/third-party/LxgwBright-Code/README.md" \
    "$STAGE/usr/share/doc/lxgw-bright-code/README.md"
install -D -m 0644 "$REPO_ROOT/third-party/LxgwBright-Code/VERSION" \
    "$STAGE/usr/share/doc/lxgw-bright-code/VERSION"
install -D -m 0644 "$REPO_ROOT/third-party/LxgwBright-Code/SHA256SUMS" \
    "$STAGE/usr/share/doc/lxgw-bright-code/SHA256SUMS"
install -D -m 0644 "$REPO_ROOT/third-party/README.md" \
    "$STAGE/usr/share/doc/lxgw-bright-code/PROVENANCE.md"
chroot "$STAGE" /usr/bin/fc-cache -f >/dev/null
chroot "$STAGE" /usr/bin/fc-match -f '%{family}\n' 'LXGW Bright Code' \
    | grep -qx 'LXGW Bright Code' || {
        echo "fontconfig cannot resolve LXGW Bright Code" >&2
        exit 1
    }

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
Built during Zoncise rootfs construction; installed into /usr/bin/ms-sys.
The Ubuntu 26.04 archive does not provide a ms-sys package, so this binary is
installed outside dpkg.
EOF
rm -rf "$MSYS_TMP"

log "Cleaning rootfs temporary apt state"
rm -f "$STAGE/usr/sbin/policy-rc.d"
rm -f "$STAGE/tmp/zoncise-packages.txt"
rm -rf "$STAGE/var/lib/apt/lists/"*
rm -rf "$STAGE/var/cache/apt/archives/"*.deb "$STAGE/var/cache/apt/archives/partial/"*
rm -f "$STAGE/etc/resolv.conf"
ln -s ../run/systemd/resolve/stub-resolv.conf "$STAGE/etc/resolv.conf"

log "Cleaning up mounts"
for p in "${MOUNTS[@]}"; do
    if mountpoint -q "$p"; then umount "$p"; fi
done
MOUNTS=()

if [ -e "$ROOTFS" ]; then
    log "Preserving existing rootfs as ${ROOTFS}.old"
    rm -rf "${ROOTFS}.old"
    mv "$ROOTFS" "${ROOTFS}.old"
fi
mv "$STAGE" "$ROOTFS"

log "Rootfs ready: $ROOTFS"
du -sh "$ROOTFS"
