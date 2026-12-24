# Zoncise

### ⚠️ 使用警告

本版本为早期技术预览版本，不适用于生产环境。
AI Agent 具有执行系统命令、修改磁盘分区及文件系统的能力。模型可能产生错误判断或执行非预期操作。
请优先使用虚拟机或独立测试设备，并提前备份重要数据。

[English](README.md) | [简体中文](README.zh-CN.md)

> 友情链接：[LINUX DO](https://linux.do/)

## Acknowledgements

Thanks to [jpz4085](https://github.com/jpz4085) for
[BCD-SYS](https://github.com/jpz4085/BCD-SYS), Henrik Carlqvist for
[MS-SYS](http://ms-sys.sourceforge.net/), the
[kmscon](https://github.com/kmscon/kmscon) project for the KMS/DRM system
console, and [LXGW](https://github.com/lxgw) for
[LXGW Bright Code](https://github.com/lxgw/LxgwBright-Code).

kmscon is installed from the Ubuntu `kmscon` package; its complete copyright
and license information is installed at
`/usr/share/doc/kmscon/copyright`. LXGW Bright Code is licensed under the SIL
Open Font License 1.1; the full license text and copyright notices are
vendored in
[`third-party/LxgwBright-Code/OFL.txt`](third-party/LxgwBright-Code/OFL.txt).

## One-command rootfs build

```bash
sudo ./build.sh
```

This builds a fresh live rootfs at
`../Zoncise-build/build/rootfs` from the Ubuntu base rootfs and repository
overlay. The previous rootfs, if present, is kept as `rootfs.old`.

The script downloads the Ubuntu base tarball, Ubuntu packages, and the
Subiquity snap seed automatically when they are not already cached.

The build requires root, `gcc`, `g++`, `make`, `libncurses` and `libssl`
development headers, network access, `curl`, and `snap`. Cached resources are
stored in `../Zoncise-build/Resources/` when available.

### AI build prompt

复制下面这段提示词给 AI，可以让它直接执行 rootfs 和 ISO 构建：

```text
请在当前 Zoncise 仓库中自动完成 rootfs 和可启动 ISO 的构建，并实际执行命令，不要只输出计划。

要求：
1. 确认当前目录是 Zoncise 仓库根目录，检查 README.md、build.sh、Resources/bcd-sys 和 rootfs-overlay 是否存在。
2. 执行 `sudo ./build.sh` 构建 rootfs。脚本需要网络、snap、curl、gcc、g++、make、libncurses 和 libssl 开发头文件；缺少依赖时先安装或停止并说明原因。
3. rootfs 输出到 `../Zoncise-build/build/rootfs`。参考 README.md 的 Build 章节，先将新 rootfs 同步到 `../Zoncise-build/build/live-stage`（参考现有 live-stage 与 rootfs 的差异，保留必要的 live 文件），再生成 `iso/live/filesystem.squashfs`，并使用仓库内的 `iso/` 骨架（`live/vmlinuz`、`live/initrd`、`boot/grub/grub.cfg`）组装 ISO。
4. 最终 ISO 必须是 `../Zoncise-build/build/zoncise-amd64.iso`，volume label 为 `ZONCISE`，GRUB 菜单项为 `Zoncise (live)`。
5. 不要删除或改写 Git 仓库中的源码，不要自动执行 git push，不要写入任何 U 盘或磁盘设备；只构建 ISO。
6. 如果仓库内 `iso/`、`initrd/` 或其他构建骨架不存在，先报告缺少的文件，不要凭空生成或伪造 initrd。
7. 构建完成后验证：ISO 文件存在、SHA256、xorriso/El Torito 信息、squashfs 中包含 `/usr/local/bin/bcd-sys`、`/usr/local/sbin/mainmenu`、`/usr/bin/kmscon`、`/etc/kmscon/kmscon.conf`、`/usr/local/sbin/kmscon-dpi-update`、`/opt/zoncise/harness/main`、`/usr/share/fonts/truetype/lxgw-bright-code/LXGWBrightCode-Regular.ttf`、`/usr/share/doc/lxgw-bright-code/copyright`、`/usr/share/doc/kmscon/copyright`、`/root/AGENTS.md` 和 `/root/TOOLS.md`。如果主机有 QEMU/OVMF，请做一次 UEFI 启动验证；否则明确说明未做启动验证。
8. 最后报告：执行的命令、rootfs 路径、ISO 路径、SHA256、ISO 大小、验证结果，以及任何失败或缺失项。
```

This repository builds a Linux live deployment environment and the host-side
tools needed to install an operating system on a target machine.

Last updated: 2026-12-24.

## Layout

| Path | Purpose |
|---|---|
| `mainmenu/` | C++ ncurses network/proxy setup menu |
| `Zoncise-Agent-Runtime/Zoncise-Project/` | C++ ncurses Zoncise agent harness source |
| `Resources/bcd-sys/` | BCD-SYS upstream source and templates |
| `Resources/userspace-packages.txt` | Package manifest of the live rootfs |
| `third-party/` | Vendored third-party assets, including the LXGW Bright Code font |
| `initrd/` | Unpacked live initrd source |
| `iso/` | ISO boot skeleton (vmlinuz, initrd, GRUB config) |
| `scripts/` | Helper scripts such as `pack-initrd.sh` |
| `Lab/` | Image-side agent instructions and tool list |

The generated rootfs, live staging tree, and ISO images are kept outside Git
in `../Zoncise-build/`. The latest image is:

```text
../Zoncise-build/build/zoncise-amd64.iso
```

## Live image

The live image is built from an Ubuntu 26.04.1 rootfs with:

- kernel `7.0.0-48-generic`
- kmscon KMS/DRM console with the LXGW Bright Code font on `tty1` and VTs
- Zoncise agent harness at `/opt/zoncise/harness/main`; `/opt/zoncise/harness`
  is on `PATH` and `ZONCISE_HARNESS` points to the binary
- `systemd-networkd` and `systemd-resolved`
- Wi-Fi support for `wl*` and `mlan*` interfaces
- Marvell `mwifiex` firmware and in-tree `cfg80211` for Surface-class hardware
- `wpa_supplicant`, `iw`, `rfkill`, and `iwlwifi`/Marvell firmware
- OpenSSH with root password login enabled after mainmenu sets a root password
- `rsync`, `wimlib-imagex`, `hivex`, `hivexregedit`, `ntfs-3g`
- `squashfs-tools`
- BCD-SYS at `/usr/local/bin/bcd-sys`
- agent instructions at `/root/AGENTS.md` and tool inventory at
  `/root/TOOLS.md`

The live root is loaded into RAM with `toram`; the initramfs copies
`filesystem.squashfs` to tmpfs, unmounts the ISO medium, and uses a RAM-backed
overlay. After boot, the USB installer is no longer required.

The GRUB command line includes:

```text
boot=live toram root=/dev/ram0 console=tty0 console=ttyS0,115200n8
```

## Tool inventory

See [TOOLS.md](TOOLS.md) for the full categorized tool list with versions and
known gaps. Highlights:

Partitioning and filesystems:

- `fdisk`, `sfdisk`, `cfdisk`, `sgdisk`, `gdisk`, `parted`
- `blkid`, `lsblk`, `wipefs`, `partprobe`, `partx`
- `mkfs.vfat`, `mkfs.ntfs`, `ntfs-3g`, `ntfsfix`, `ntfsclone`, `ntfsresize`
- `mkfs.ext4`, `mkfs.xfs`, `mkfs.btrfs`, `mkfs.exfat`, `fsck.exfat`
- `mkfs.f2fs`, `fsck.f2fs`, `mkswap`, `cryptsetup`
- `testdisk`, `photorec`

Windows deployment:

- `wimlib-imagex`, `wimapply`, `wiminfo`, `wimextract`, `wimcapture`
- `hivexsh`, `hivexregedit`, `hivexget`, `chntpw`, `efibootmgr`
- `ms-sys`
- `bcd-sys` and its helpers, with data at `/usr/local/share/BCD-SYS`

Linux installation and BIOS boot:

- `subiquity` 26.04.1 and `curtin` (seeded via `snapd`, with `core24`)
- `grub-pc-bin` with `/usr/lib/grub/i386-pc` modules for BIOS targets
- `mksquashfs` / `unsquashfs` for inspecting and unpacking images

Network, download, and diagnostics:

- `curl`, `wget`, `aria2c`, `git`, `rsync`
- `ssh`, `scp`, `sftp`, `openssl`, `jq`, `tcpdump`

Archives and editors:

- `zip`, `unzip`, `7z`, `cabextract`, `tar`, `xz`, `zstd`, `gzip`
- `nano`, `vim`

`ms-sys` is not available in the Ubuntu 26.04 archive; it was built from
upstream 2.8.0 and installed as `/usr/bin/ms-sys`. Provenance is stored at
`/usr/share/doc/ms-sys/README`.

## mainmenu

`mainmenu` runs on `tty1` inside kmscon and provides root password setup,
network selection, HTTP proxy configuration, laptop battery status, an
`Agent` entry for the Zoncise harness, `Poweroff`/`Reboot` actions, and a root
shell. It is started
by `mainmenu.service`, which uses kmscon's login mode. `kmsconvt@tty1.service`
is masked so that the menu is the only owner of `tty1`, while other VTs use
`kmsconvt@` through the `autovt@` alias. If kmscon cannot start, systemd
starts `mainmenu-console.service` and the menu runs directly on the kernel
`tty1` as a fallback. See [mainmenu/README.md](mainmenu/README.md).

Wi-Fi currently supports open networks and WPA/WPA2-PSK. WPA3-SAE and
802.1X/enterprise networks are not yet implemented.

## kmscon

The live rootfs installs Ubuntu's `kmscon` package. The configuration at
`/etc/kmscon/kmscon.conf` uses the Pango font engine with `LXGW Bright Code`
at 16px, and sets `TERM=xterm-256color` for sessions. New VTs use
`kmsconvt@` through the `autovt@` alias; `tty1` is handled by
`mainmenu.service` as described above.

Before kmscon starts, `kmscon-dpi-update` (run as an `ExecStartPre` hook by
`mainmenu.service` and the `kmsconvt@` drop-in) reads the connected DRM
connector's EDID and updates `font-dpi` in `/etc/kmscon/kmscon.conf`. The
16pt font size is kept; the PPI changes the rendered pixel height. When EDID
physical dimensions are missing or implausible, it falls back to a
resolution-based scale (192/144/96 DPI). kmscon has a single font setting,
so mixed-DPI multi-monitor setups use one chosen value; the kernel-console
fallback and GRUB menu are not scaled.

The font family is vendored under
[`third-party/LxgwBright-Code/`](third-party/LxgwBright-Code/) as unmodified
TTF files licensed under SIL OFL 1.1. The build verifies the recorded
checksums, installs the fonts to
`/usr/share/fonts/truetype/lxgw-bright-code/`, installs the license,
README, version, checksums, and provenance documents under
`/usr/share/doc/lxgw-bright-code/`, and refreshes the fontconfig cache.
kmscon's own copyright file is installed by its Ubuntu package at
`/usr/share/doc/kmscon/copyright`. See
[third-party/README.md](third-party/README.md) for provenance and license
details.

## Zoncise harness

`build.sh` compiles the harness from
`Zoncise-Agent-Runtime/Zoncise-Project` on the host and installs the binary as
`/opt/zoncise/harness/main`. `/etc/profile.d/10-zoncise-harness.sh` and
`/etc/environment` add `/opt/zoncise/harness` to `PATH` and export
`ZONCISE_HARNESS=/opt/zoncise/harness/main`.

The harness starts its TUI in `~/zoncise-harness`. Its model provider, API
key, and model ID can be supplied through `ZONCISE_PROVIDER`,
`ZONCISE_API_KEY`, and `ZONCISE_MODEL`, or entered on the setup screen. The
API key is kept in process memory only. Additional `ZONCISE_*` variables for
UI scale, theme, language, context window, and tool timeout are described in
the harness's built-in help. The harness is MIT-licensed; its license is
installed at `/opt/zoncise/harness/LICENSE`.

## Windows deployment

The Windows research path uses:

1. GPT with ESP, MSR, and NTFS Windows partitions.
2. `wimlib-imagex apply` to expand `install.wim`.
3. BCD and boot files configured by BCD-SYS.
4. UEFI/BIOS boot entry creation as needed.

BCD-SYS replaces the earlier custom BCD builder. It is a GPLv3 shell utility
from <https://github.com/jpz4085/BCD-SYS> that copies the Windows
boot files and builds both the main BCD store and the recovery store. It uses
its own Windows 10/11 equivalent template instead of the target
`Windows\System32\Config\BCD-Template`.

Installed entry points:

```text
/usr/local/bin/bcd-sys
/usr/local/bin/attach-vhdx
/usr/local/bin/detach-vhdx
/usr/local/share/BCD-SYS/
```

Example for a UEFI target:

```bash
bcd-sys -f uefi -s /mnt/esp -c /mnt/win
```

BCD-SYS dependencies installed in the image include `hivexsh`,
`hivexregedit`, `peres`/`readpe` (pev), `xxd`, `hexdump`, `fatattr`,
`setfattr`, `ms-sys`, `efibootmgr`, and `qemu-nbd`/`qemu-img` for VHDX
support. The upstream source is vendored in `Resources/bcd-sys/`.

A local integration patch ensures `EFI/Microsoft/Recovery` exists before
writing the recovery BCD.

## Validation status

On 2026-12-20, BCD-SYS (upstream commit
`b87f498568b661f65af15f4f8a5273da4d6a4fe8`) was tested against Windows 10
Enterprise LTSC 2019 in QEMU/OVMF:

```bash
bcd-sys -f uefi -s /mnt/esp -c /mnt/win
```

The generated main BCD had `KeyName=BCD00000000`, `System=1`, and
`FirmwareModified=1`; its OS loader had no WinPE marker (`26000022`).
BCD-SYS also created the recovery BCD. Windows Boot Manager reached the
Chinese Windows 10 OOBE screen.

One VM-only display issue was observed: with the default QXL video device,
the OOBE went black after the welcome quote. Switching the libvirt video
model to standard VGA restored the OOBE UI; this was not a BCD or Windows
installation failure. After advancing past the region/language page, the VM
again showed a black screen with QEMU CPU active but no disk activity and an
unresponsive Shift+F10. This is a post-boot OOBE/VM display or OOBE-state
issue rather than a boot-chain failure; reaching the OOBE page already
validates the BCD and Windows Boot Manager path.

An earlier VMware test confirmed that the QEMU black screen was a QEMU/OVMF
display or OOBE-state issue rather than a BCD or Windows deployment failure.

On 2026-12-20, the image was extended with `grub-pc-bin`, `snapd`, and a local
snap seed for `core24`, `snapd`, and `subiquity` (which contains `curtin`).
The rebuilt ISO booted and seeded the snaps without network access; `snap list`
reported `core24`, `snapd`, and `subiquity`, and both `curtin --help` and
`subiquity --help` worked. `/usr/lib/grub/i386-pc` contained 320 BIOS modules.

## Build

The mainmenu is built with:

```bash
cd mainmenu
make
install -m 0755 mainmenu ../Zoncise-build/build/rootfs/usr/local/sbin/mainmenu
```

`build.sh` also installs both `mainmenu.service` and
`mainmenu-console.service`, copies the rootfs overlay (including the kmscon
configuration), and installs the LXGW Bright Code font and its license
documents. It also builds and installs the Zoncise harness.

The ISO rootfs is then re-staged, squashed with `mksquashfs`, and assembled
with `grub-mkrescue`. The live initrd source is in `initrd/`; regenerate the
packed initrd in `iso/live/initrd` with:

```bash
sudo ./scripts/pack-initrd.sh
```

The squashfs filesystem uses zstd compression at level 19:

```bash
mksquashfs ../Zoncise-build/build/live-stage \
  iso/live/filesystem.squashfs \
  -noappend -comp zstd -Xcompression-level 19 -b 131072
grub-mkrescue -V ZONCISE \
  -o ../Zoncise-build/build/zoncise-amd64.iso \
  iso
```

`iso/live/filesystem.squashfs` is a generated build artifact and is ignored
by Git.

## License

Zoncise is licensed under the GNU General Public License v3.0 only
(`GPL-3.0-only`). See [LICENSE](LICENSE).

The vendored BCD-SYS source is also GPLv3; its license is included at
`Resources/bcd-sys/LICENSE`.

The Zoncise agent harness is MIT-licensed; its license is included at
`Zoncise-Agent-Runtime/Zoncise-Project/LICENSE`.

## MCP and skill roadmap

The intended agent integration is:

1. a deterministic installer engine with high-level JSON actions;
2. an MCP server exposing only `plan`, `execute`, `status`, and verification
   tools, never a raw shell;
3. a `SKILL.md` that requires disk inventory, a presented install plan, and
   explicit confirmation before destructive actions.

This is planned work; the current ISO is still a live deployment and network
preparation environment rather than a one-command installer.
