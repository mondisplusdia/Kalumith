# Zoncise 工具清单

最后更新：2026-12-20

基础环境：

```text
Ubuntu 26.04.1 LTS
Linux 7.0.0-48-generic
systemd 259.9
Python 3.14.4
snapd 2.78+ubuntu26.04
```

下列工具均已安装到 live 镜像中。带“手动安装”的条目不在 Ubuntu 软件包
索引中，来源见对应说明。

## 1. 分区、卷与磁盘管理

| 工具 | 用途 | 版本 / 备注 |
|---|---|---|
| `fdisk` | 传统 MBR 分区 | util-linux 2.41.3 |
| `sfdisk` | 脚本化分区 | util-linux 2.41.3 |
| `cfdisk` | 交互式分区 | util-linux 2.41.3 |
| `sgdisk` | GPT 分区 | gdisk 1.0.10 |
| `gdisk` | GPT 交互式分区 | gdisk 1.0.10 |
| `parted` | 分区和分区表管理 | 3.6 |
| `blkid` | 查看 UUID、LABEL、PARTUUID |  |
| `lsblk` | 树状查看块设备 |  |
| `wipefs` | 清除文件系统、分区表签名 |  |
| `partprobe` | 通知内核重读分区表 |  |
| `partx` | 读取/更新内核分区表 |  |
| `dmsetup` | device-mapper 管理 |  |
| `cryptsetup` | LUKS 加密卷 | 2.8.4 |
| `mount` / `umount` | 挂载/卸载 |  |
| `findmnt` | 查看挂载关系 |  |
| `dd` | 原始块读写 | coreutils |

未安装的常用分区相关工具：

- `mdadm`
- LVM：`lvm`、`pvcreate`、`vgcreate`、`lvcreate`
- `gparted`
- `partclone`
- `ddrescue`

## 2. 文件系统

| 工具 | 用途 | 版本 / 备注 |
|---|---|---|
| `mkfs.vfat` / `mkfs.fat` | 创建 FAT/FAT32 | dosfstools 4.2 |
| `fsck.vfat` / `fsck.fat` / `dosfsck` | FAT 检查修复 | dosfstools 4.2 |
| `mkfs.ntfs` / `mkntfs` | 创建 NTFS | ntfs-3g 2022.10.3 |
| `ntfs-3g` / `mount.ntfs` | 挂载 NTFS | ntfs-3g 2022.10.3 |
| `ntfsfix` | 修复 NTFS 基本问题 | ntfs-3g 2022.10.3 |
| `ntfsclone` | 克隆 NTFS | ntfs-3g 2022.10.3 |
| `ntfsresize` | 调整 NTFS 大小 | ntfs-3g 2022.10.3 |
| `ntfslabel` | 修改 NTFS 标签 | ntfs-3g 2022.10.3 |
| `mkfs.ext4` / `mke2fs` | 创建 ext4 | e2fsprogs 1.47.2 |
| `e2fsck` / `resize2fs` | ext 检查/调整 | e2fsprogs 1.47.2 |
| `mkfs.xfs` / `xfs_repair` | XFS 创建/修复 | xfsprogs 6.18.0 |
| `mkfs.btrfs` / `btrfs` | Btrfs 创建/管理 | btrfs-progs 6.17.1 |
| `mkfs.exfat` / `fsck.exfat` | exFAT 创建/检查 | exfatprogs 1.3.2 |
| `mkfs.f2fs` / `fsck.f2fs` | F2FS 创建/检查 | f2fs-tools 1.16.0 |
| `mkswap` / `swapon` | 创建/启用 swap |  |

`testdisk`/`photorec` 属于恢复工具，见下一节。

## 3. 数据恢复与检查

| 工具 | 用途 | 版本 |
|---|---|---|
| `testdisk` | 分区恢复、启动修复 | 7.2 |
| `photorec` | 文件恢复 | 7.2 |
| `ntfsfix` | NTFS 基本修复 | ntfs-3g |
| `ntfsclone` | NTFS 克隆/备份 | ntfs-3g |
| `fsck.*` | 各文件系统检查 | 见上一节 |

未安装：

- `ddrescue`
- `partclone`
- `sleuthkit`

## 4. Windows 安装与 WIM

| 工具 | 用途 | 版本 |
|---|---|---|
| `wimlib-imagex` | WIM 查看、应用、提取、捕获 | 1.14.5 |
| `wimapply` | `wimlib-imagex apply` 别名 | 1.14.5 |
| `wiminfo` | WIM 信息 | 1.14.5 |
| `wimextract` | 从 WIM 提取文件 | 1.14.5 |
| `wimcapture` | 创建 WIM | 1.14.5 |
| `chntpw` | 离线编辑 Windows 注册表/用户 | 140201 |
| `ms-sys` | 写入 Windows 兼容 MBR/分区引导记录 | 2.8.0（手动安装） |
| `efibootmgr` | 管理 UEFI 启动项 | 18 |

`ms-sys` 说明：

- Ubuntu 26.04 软件仓库不提供 `ms-sys` 包；
- 从上游 2.8.0 源码编译安装；
- 可执行文件：`/usr/bin/ms-sys`；
- 来源与校验信息：`/usr/share/doc/ms-sys/README`；
- 许可证：GPLv2，原文位于 `/usr/share/doc/ms-sys/copyright`。

未安装：

- `dism`
- `bcdboot.exe`
- `bcdedit`
- `bootrec`
- `bootsect`
- `imagex`

## 5. Windows BCD 启动

| 工具 | 用途 | 位置 |
|---|---|---|
| `hivexsh` | 读写注册表 hive | `/usr/bin/hivexsh` |
| `hivexregedit` | 导出/合并 hive 注册表 | `/usr/bin/hivexregedit` |
| `hivexget` | 查询 hive | `/usr/bin/hivexget` |
| `bcd-sys` | 配置 Windows 启动文件、主 BCD 和恢复 BCD | `/usr/local/bin/bcd-sys` |
| BCD-SYS 数据 | BCD 模板、辅助脚本和帮助 | `/usr/local/share/BCD-SYS/` |
| `peres` / `readpe` | PE 文件和 bootmgfw 版本检查 | pev 包 |
| `xxd` / `hexdump` | BCD GUID 和二进制数据处理 |  |
| `fatattr` / `setfattr` | 设置 FAT/NTFS 启动文件属性 |  |
| `ms-sys` | BIOS 目标写入 MBR/分区引导记录 | 手动安装 |
| `qemu-nbd` / `qemu-img` | VHDX 虚拟磁盘挂载支持 | qemu-utils |

BCD-SYS 来自 <https://github.com/jpz4085/BCD-SYS>，上游 commit：

```text
b87f498568b661f65af15f4f8a5273da4d6a4fe8
```

它不再依赖目标 Windows 分区里的 `BCD-Template`，而是使用
`/usr/local/share/BCD-SYS/Templates/BCD-NEW` 和配套的 `winload.reg`、
`recovery.reg` 模板。支持 UEFI、BIOS、BOTH，以及 VHDX 原生启动。

典型用法：

```bash
bcd-sys --help
bcd-sys -f uefi -s /mnt/esp -c /mnt/win
```

许可证为 GPLv3，原文位于：

```text
/usr/local/share/BCD-SYS/LICENSE
```

## 6. 网络、无线与远程连接

| 工具 | 用途 | 版本 / 备注 |
|---|---|---|
| `ip` | 网络配置/查看 | iproute2 6.19.0 |
| `networkctl` | systemd-networkd 管理 |  |
| `resolvectl` | DNS/resolved 管理 |  |
| `iw` | Wi-Fi 扫描/连接信息 | 6.17 |
| `wpa_supplicant` | WPA/WPA2 认证 |  |
| `wpa_cli` | wpa_supplicant 控制 |  |
| `rfkill` | 无线电开关 | util-linux 2.41.3 |
| `ethtool` | 网卡状态/参数 | 6.19 |
| `dhcpcd` | DHCP 客户端 |  |
| `ping` | ICMP 测试 |  |
| `ss` | 套接字/端口查看 |  |
| `ssh` / `scp` / `sftp` | SSH 客户端 | OpenSSH 10.2p1 |
| `sshd` | SSH 服务端 | OpenSSH 10.2p1 |
| `rsync` | 文件同步 | 3.5.2 |
| `openssl` | TLS/证书/加解密 | 3.5.5 |
| `tcpdump` | 抓包 | 4.99.6 |

未安装：

- `dig` / `host` / `nslookup`
- `traceroute`
- `nmap`
- `tcpdump` 以外的高级抓包分析器
- `ifconfig` / `route`
- `netstat`

## 7. 下载与传输

| 工具 | 用途 | 版本 |
|---|---|---|
| `curl` | HTTP/HTTPS/FTP 等下载 | 8.18.0 |
| `wget` | HTTP/HTTPS/FTP 下载 | 1.25.0 |
| `aria2c` | 多连接下载 | 1.37.0 |
| `git` | Git 仓库/版本控制 | 2.53.0 |
| `rsync` | 增量同步、进度显示、断点续传（`--progress`、`--partial`、`--append-verify`） | 3.5.2 |
| `ssh` / `scp` / `sftp` | SSH 传输 | OpenSSH 10.2p1 |

## 8. 压缩、归档与解包

| 工具 | 用途 |
|---|---|
| `tar` | tar 归档 |
| `gzip` / `gunzip` | gzip |
| `xz` / `unxz` | xz |
| `zstd` | zstd |
| `zip` / `unzip` | ZIP |
| `7z` | 7-Zip（7zip 26.00） |
| `cabextract` | CAB 解包（1.11） |

## 9. 编辑与脚本

| 工具 | 用途 |
|---|---|
| `nano` | 轻量文本编辑器 |
| `vim` / `vi` | Vim 编辑器 |
| `python3` | Python 3.14.4 |
| `git` | 版本控制 |

未安装：

- `gcc` / `g++`
- `make`
- `cmake`
- `ninja`
- `pip3`
- `less`

## 10. 诊断与硬件

| 工具 | 用途 |
|---|---|
| `lspci` | PCI 设备 |
| `lsusb` | USB 设备 |
| `tcpdump` | 网络抓包 |
| `journalctl` | systemd 日志 |
| `dmesg` | 内核日志 |
| `systemd-analyze` | 启动分析 |

未安装：

- `smartctl`（smartmontools）
- `nvme`（nvme-cli）
- `lsof`

## 11. Live 镜像相关

| 工具 | 用途 |
|---|---|
| `mksquashfs` / `unsquashfs` | SquashFS 制作/查看/解包（`unsquashfs -l`、`unsquashfs -d`，squashfs-tools 4.7.5） |
| `kmscon` | KMS/DRM 系统控制台；tty1 运行 mainmenu，其余 VT 通过 `autovt@` 启动 |
| `kmscon-dpi-update` | kmscon 启动前按显示 EDID 更新 `font-dpi` |
| `mainmenu` | tty1 网络/代理/root 密码菜单 |
| `main`（Zoncise harness） | `/opt/zoncise/harness/main`，AI Agent TUI；`PATH` 中可直接运行 `main` |
| `LXGW Bright Code` | kmscon 控制台字体（SIL OFL 1.1，`/usr/share/fonts/truetype/lxgw-bright-code/`） |
| `bcd-sys` | Windows BCD/启动文件配置 |
| `curl` / `wget` / `aria2c` | 联网下载依赖 |

Live 启动参数包含：

```text
boot=live toram root=/dev/ram0 console=tty0 console=ttyS0,115200n8
```

## 12. Linux 安装与 BIOS 引导

### BIOS 启动

| 工具 | 用途 | 版本 / 备注 |
|---|---|---|
| `grub-pc-bin` | GRUB `i386-pc` BIOS 模块 | 2.14；`/usr/lib/grub/i386-pc` 共 320 个模块 |
| `grub-install` | 支持 `--target=i386-pc` 写入 BIOS 引导 | 2.14 |

### Subiquity / curtin

Ubuntu 26.04 的 Subiquity 以 snap 形式发布，`curtin` 打包在 Subiquity
snap 内，不是独立的 apt 包。

| 组件 | 用途 | 版本 / 说明 |
|---|---|---|
| `snapd` / `snap` | Snap 运行时与管理 | 2.78+ubuntu26.04 |
| `snapd` snap | Snap 自带 snapd | 2.78，rev 28332 |
| `core24` snap | Subiquity 基础 snap | 20261106，rev 2322 |
| `subiquity` snap | Ubuntu Server 安装器 | 26.04.1，rev 7403，classic |
| `curtin` | Subiquity 内的安装引擎 | 24.0.0-197-gab0c9258d，随 Subiquity 打包 |
| `subiquity` | TUI 安装器命令 | `/usr/local/bin/subiquity` → `snap run subiquity` |
| `curtin` | 安装引擎命令 | `/usr/local/bin/curtin` → `snap run subiquity.curtin` |

Seed 已写入：

```text
/var/lib/snapd/seed/seed.yaml
/var/lib/snapd/seed/snaps/
/var/lib/snapd/seed/assertions/
```

模型断言使用 `generic-classic`。首次启动时由 `snapd` 完成本地 seed，
无需联网。验证结果：

```text
snap list
Name       Version   Rev    Tracking       Publisher    Notes
core24     20261106  2322   latest/stable  canonical**  base
snapd      2.78      28332  latest/stable  canonical**  snapd
subiquity  26.04.1   7403   26.04/stable   canonical**  classic
```

`subiquity` 和 `curtin` 命令已可用；Subiquity 不会自动接管 tty1，仍由
kmscon 中的 `mainmenu` 管理安装入口。

## 13. 已知不包含

如果目标流程需要，以下项目需要另行安装或通过其他方式提供：

- Windows 原生启动工具：`bcdboot.exe`、`bcdedit`、`dism`、`bootrec`、`bootsect`
- 磁盘阵列/逻辑卷：`mdadm`、LVM
- 分区恢复/镜像：`gparted`、`partclone`、`ddrescue`
- 硬件工具：`smartmontools`、`nvme-cli`
- 编译工具链：`gcc`、`make`、`cmake`、`pip`
- 网络诊断：`dig`、`nmap`、`traceroute`、`netstat`
- Windows BCD 由 `/usr/local/bin/bcd-sys` 配置
