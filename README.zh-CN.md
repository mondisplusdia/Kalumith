# Zoncise

## Use it at your own risk    本作品不保证你的数据安全，请谨慎使用

[English](README.md) | [简体中文](README.zh-CN.md)

> 友情链接：[LINUX DO](https://linux.do/)

## 致谢

感谢 [jpz4085](https://github.com/jpz4085) 的
[BCD-SYS](https://github.com/jpz4085/BCD-SYS)，Henrik Carlqvist 的
[MS-SYS](http://ms-sys.sourceforge.net/)，[kmscon](https://github.com/kmscon/kmscon)
项目提供的 KMS/DRM 系统控制台，以及 [LXGW](https://github.com/lxgw) 的
[LXGW Bright Code](https://github.com/lxgw/LxgwBright-Code)。

kmscon 通过 Ubuntu 的 `kmscon` 软件包安装，完整版权与许可证信息保存在
镜像内的 `/usr/share/doc/kmscon/copyright`。LXGW Bright Code 使用 SIL Open
Font License 1.1 授权，完整许可证文本与版权声明保存在
[`third-party/LxgwBright-Code/OFL.txt`](third-party/LxgwBright-Code/OFL.txt)。

## 一键构建 rootfs

```bash
sudo ./build.sh
```

该命令会基于 Ubuntu base rootfs 和仓库中的 overlay，在
`../Zoncise-build/build/rootfs` 构建一个全新的 live rootfs。如果目标目录
已存在，旧 rootfs 会保留为 `rootfs.old`。

当资源尚未缓存时，脚本会自动下载 Ubuntu base 压缩包、Ubuntu 软件包和
Subiquity snap seed。

构建需要 root、`gcc`、`g++`、`make`、`libncurses` 和 `libssl` 开发头文件、
网络、`curl` 和 `snap`。缓存资源保存在 `../Zoncise-build/Resources/`。

### AI 构建提示词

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

本仓库用于构建 Linux live 部署环境，以及向目标机器安装操作系统所需的
主机侧工具。

最后更新：2026-12-24。

## 目录结构

| 路径 | 用途 |
|---|---|
| `mainmenu/` | C++ ncurses 网络/代理设置菜单 |
| `Zoncise-Agent-Runtime/Zoncise-Project/` | C++ ncurses Zoncise Agent Harness 源码 |
| `Resources/bcd-sys/` | BCD-SYS 上游源码和模板 |
| `Resources/userspace-packages.txt` | live rootfs 的软件包清单 |
| `third-party/` | 仓库内置的第三方资源，包括 LXGW Bright Code 字体 |
| `initrd/` | 解包后的 live initrd 源码 |
| `iso/` | ISO 启动骨架（vmlinuz、initrd、GRUB 配置） |
| `scripts/` | 辅助脚本，例如 `pack-initrd.sh` |
| `Lab/` | 镜像内的 Agent 指令和工具清单 |

生成的 rootfs、live 暂存目录和 ISO 镜像不提交到 Git，而是保存在
`../Zoncise-build/`。最新镜像位置：

```text
../Zoncise-build/build/zoncise-amd64.iso
```

## Live 镜像

Live 镜像基于 Ubuntu 26.04.1 rootfs 构建，包含：

- 内核 `7.0.0-48-generic`
- 在 `tty1` 和各个 VT 上使用 LXGW Bright Code 字体的 kmscon KMS/DRM 控制台
- 位于 `/opt/zoncise/harness/main` 的 Zoncise Agent Harness；`/opt/zoncise/harness`
  已加入 `PATH`，`ZONCISE_HARNESS` 指向该二进制
- `systemd-networkd` 和 `systemd-resolved`
- 针对 `wl*` 和 `mlan*` 接口的 Wi-Fi 支持
- Marvell `mwifiex` 固件和内核树内 `cfg80211`，适用于 Surface 类硬件
- `wpa_supplicant`、`iw`、`rfkill`，以及 `iwlwifi`/Marvell 固件
- OpenSSH；mainmenu 设置 root 密码后启用 root 密码登录
- `rsync`、`wimlib-imagex`、`hivex`、`hivexregedit`、`ntfs-3g`
- `squashfs-tools`
- 位于 `/usr/local/bin/bcd-sys` 的 BCD-SYS
- Agent 指令 `/root/AGENTS.md` 和工具清单 `/root/TOOLS.md`

Live root 会通过 `toram` 加载到内存；initramfs 将
`filesystem.squashfs` 复制到 tmpfs，卸载 ISO 介质，并使用内存支持的
overlay。启动后不再需要 USB 安装介质。

GRUB 命令行包含：

```text
boot=live toram root=/dev/ram0 console=tty0 console=ttyS0,115200n8
```

## 工具清单

完整的分类工具列表、版本和已知缺口见 [TOOLS.md](TOOLS.md)。重点工具：

分区和文件系统：

- `fdisk`、`sfdisk`、`cfdisk`、`sgdisk`、`gdisk`、`parted`
- `blkid`、`lsblk`、`wipefs`、`partprobe`、`partx`
- `mkfs.vfat`、`mkfs.ntfs`、`ntfs-3g`、`ntfsfix`、`ntfsclone`、`ntfsresize`
- `mkfs.ext4`、`mkfs.xfs`、`mkfs.btrfs`、`mkfs.exfat`、`fsck.exfat`
- `mkfs.f2fs`、`fsck.f2fs`、`mkswap`、`cryptsetup`
- `testdisk`、`photorec`

Windows 部署：

- `wimlib-imagex`、`wimapply`、`wiminfo`、`wimextract`、`wimcapture`
- `hivexsh`、`hivexregedit`、`hivexget`、`chntpw`、`efibootmgr`
- `ms-sys`
- `bcd-sys` 及其辅助工具，数据位于 `/usr/local/share/BCD-SYS`

Linux 安装和 BIOS 引导：

- `subiquity` 26.04.1 和 `curtin`（通过 `snapd` 预置，并包含 `core24`）
- `grub-pc-bin`，包含用于 BIOS 目标的 `/usr/lib/grub/i386-pc` 模块
- `mksquashfs` / `unsquashfs`，用于检查和解包镜像

网络、下载和诊断：

- `curl`、`wget`、`aria2c`、`git`、`rsync`
- `ssh`、`scp`、`sftp`、`openssl`、`jq`、`tcpdump`

压缩包和编辑器：

- `zip`、`unzip`、`7z`、`cabextract`、`tar`、`xz`、`zstd`、`gzip`
- `nano`、`vim`

Ubuntu 26.04 仓库中没有 `ms-sys`；它由上游 2.8.0 源码编译，并安装为
`/usr/bin/ms-sys`。来源说明保存在 `/usr/share/doc/ms-sys/README`。

## mainmenu

`mainmenu` 在 kmscon 中的 `tty1` 上运行，提供 root 密码设置、网络选择、
HTTP 代理配置、笔记本电量显示、Zoncise harness 的 `Agent` 入口、
`Poweroff`/`Reboot` 操作和 root shell。它由 `mainmenu.service` 以 kmscon 登录模式
启动。`kmsconvt@tty1.service` 已被屏蔽，以确保 `tty1` 只由菜单占用；其他
VT 通过 `autovt@` 别名使用 `kmsconvt@`。如果 kmscon 无法启动，systemd
会启动 `mainmenu-console.service`，回退到内核 `tty1` 上直接运行菜单。详见
[mainmenu/README.md](mainmenu/README.md)。

Wi-Fi 目前支持开放网络和 WPA/WPA2-PSK。WPA3-SAE 和
802.1X/企业网络尚未实现。

## kmscon

live rootfs 会安装 Ubuntu 的 `kmscon` 软件包。`/etc/kmscon/kmscon.conf`
使用 Pango 字体引擎和 16px 的 `LXGW Bright Code`，并为会话设置
`TERM=xterm-256color`。新 VT 通过 `autovt@` 别名使用 `kmsconvt@`；
`tty1` 由上述 `mainmenu.service` 管理。

在 kmscon 启动前，`kmscon-dpi-update`（由 `mainmenu.service` 和
`kmsconvt@` 的 drop-in 作为 `ExecStartPre` 执行）会读取已连接 DRM 接口的
EDID，并更新 `/etc/kmscon/kmscon.conf` 中的 `font-dpi`。字号保持 16pt，
PPI 的变化会改变最终渲染的像素高度。EDID 物理尺寸缺失或不合理时，会
按分辨率回退（192/144/96 DPI）。kmscon 只有一套字体设置，因此多屏
DPI 不一致时只会采用一个值；内核控制台回退和 GRUB 菜单不做缩放。

字体家族以未经修改的 TTF 文件形式内置在
[`third-party/LxgwBright-Code/`](third-party/LxgwBright-Code/)，使用
SIL OFL 1.1 授权。构建时会校验记录的校验和，将字体安装到
`/usr/share/fonts/truetype/lxgw-bright-code/`，将许可证、README、版本、
校验和及来源说明安装到 `/usr/share/doc/lxgw-bright-code/`，并刷新
fontconfig 缓存。kmscon 自身的版权文件由 Ubuntu 软件包安装到
`/usr/share/doc/kmscon/copyright`。来源与许可详情见
[third-party/README.md](third-party/README.md)。

## Zoncise harness

`build.sh` 会在主机上编译
`Zoncise-Agent-Runtime/Zoncise-Project`，并将二进制安装为
`/opt/zoncise/harness/main`。`/etc/profile.d/10-zoncise-harness.sh` 和
`/etc/environment` 会把 `/opt/zoncise/harness` 加入 `PATH`，并导出
`ZONCISE_HARNESS=/opt/zoncise/harness/main`。

Harness 会在 `~/zoncise-harness` 中启动 TUI。模型服务地址、API 密钥和
模型 ID 可以通过 `ZONCISE_PROVIDER`、`ZONCISE_API_KEY`、`ZONCISE_MODEL`
提供，也可以在设置页面输入；API 密钥只保留在进程内存中。界面缩放、主题、
语言、上下文窗口和工具超时等 `ZONCISE_*` 变量见 Harness 内置帮助。
Harness 使用 MIT 许可证，许可证安装于 `/opt/zoncise/harness/LICENSE`。

## Windows 部署

Windows 研究路径使用：

1. 带有 ESP、MSR 和 NTFS Windows 分区的 GPT。
2. 使用 `wimlib-imagex apply` 展开 `install.wim`。
3. 由 BCD-SYS 配置 BCD 和启动文件。
4. 根据需要创建 UEFI/BIOS 启动项。

BCD-SYS 替代了早期的自定义 BCD 构建器。它是来自
<https://github.com/jpz4085/BCD-SYS> 的 GPLv3 shell 工具，会复制 Windows
启动文件，并同时构建主 BCD store 和 recovery store。它使用自带的
Windows 10/11 等价模板，而不是目标系统中的
`Windows\System32\Config\BCD-Template`。

安装入口：

```text
/usr/local/bin/bcd-sys
/usr/local/bin/attach-vhdx
/usr/local/bin/detach-vhdx
/usr/local/share/BCD-SYS/
```

UEFI 目标示例：

```bash
bcd-sys -f uefi -s /mnt/esp -c /mnt/win
```

镜像中安装的 BCD-SYS 依赖包括 `hivexsh`、`hivexregedit`、
`peres`/`readpe`（pev）、`xxd`、`hexdump`、`fatattr`、`setfattr`、
`ms-sys`、`efibootmgr`，以及用于 VHDX 支持的 `qemu-nbd`/`qemu-img`。
上游源码已放入 `Resources/bcd-sys/`。

本地集成补丁会在写入 recovery BCD 之前确保
`EFI/Microsoft/Recovery` 存在。

## 验证状态

2026-12-20，在 QEMU/OVMF 中使用 Windows 10 Enterprise LTSC 2019 测试了
BCD-SYS（上游 commit `b87f498568b661f65af15f4f8a5273da4d6a4fe8`）：

```bash
bcd-sys -f uefi -s /mnt/esp -c /mnt/win
```

生成的主 BCD 包含 `KeyName=BCD00000000`、`System=1` 和
`FirmwareModified=1`；其 OS loader 不含 WinPE 标记（`26000022`）。
BCD-SYS 还创建了 recovery BCD。Windows Boot Manager 成功进入中文
Windows 10 OOBE 界面。

观察到一个仅与 VM 显示有关的问题：使用默认 QXL 视频设备时，OOBE 在
欢迎语后黑屏。将 libvirt 视频模型切换为标准 VGA 后，OOBE UI 恢复；这
不是 BCD 或 Windows 安装失败。在通过区域/语言页面后，VM 再次出现黑屏，
QEMU CPU 活跃但没有磁盘活动，Shift+F10 无响应。这是启动后的
OOBE/VM 显示或 OOBE 状态问题，而不是启动链失败；能进入 OOBE 页面已经
验证了 BCD 和 Windows Boot Manager 路径。

早期 VMware 测试确认，QEMU 黑屏是 QEMU/OVMF 显示或 OOBE 状态问题，
而不是 BCD 或 Windows 部署失败。

2026-12-20，镜像扩展了 `grub-pc-bin`、`snapd`，以及包含 `core24`、
`snapd` 和 `subiquity`（内含 `curtin`）的本地 snap seed。重新构建的
ISO 在无网络访问的情况下成功启动并完成 snap seed；`snap list` 显示
`core24`、`snapd` 和 `subiquity`，`curtin --help` 和
`subiquity --help` 均可正常使用。`/usr/lib/grub/i386-pc` 包含 320 个
BIOS 模块。

## 构建

mainmenu 的构建方式：

```bash
cd mainmenu
make
install -m 0755 mainmenu ../Zoncise-build/build/rootfs/usr/local/sbin/mainmenu
```

`build.sh` 还会安装 `mainmenu.service` 和 `mainmenu-console.service`，
复制 rootfs overlay（包括 kmscon 配置），并安装 LXGW Bright Code 字体及其
许可证文档。它也会编译并安装 Zoncise harness。

随后重新暂存 ISO rootfs，使用 `mksquashfs` 打包，并使用
`grub-mkrescue` 组装 ISO。live initrd 源码位于 `initrd/`；使用下面的
命令重新生成 `iso/live/initrd`：

```bash
sudo ./scripts/pack-initrd.sh
```

squashfs 文件系统使用 zstd 压缩，等级为 19：

```bash
mksquashfs ../Zoncise-build/build/live-stage \
  iso/live/filesystem.squashfs \
  -noappend -comp zstd -Xcompression-level 19 -b 131072
grub-mkrescue -V ZONCISE \
  -o ../Zoncise-build/build/zoncise-amd64.iso \
  iso
```

`iso/live/filesystem.squashfs` 是生成的构建产物，Git 会忽略它。

## 许可证

Zoncise 使用 GNU General Public License v3.0 only（`GPL-3.0-only`）授权。
详见 [LICENSE](LICENSE)。

仓库内置的 BCD-SYS 源码同样使用 GPLv3；其许可证文件位于
`Resources/bcd-sys/LICENSE`。

Zoncise Agent Harness 使用 MIT 许可证；许可证文件位于
`Zoncise-Agent-Runtime/Zoncise-Project/LICENSE`。

## MCP 与 Skill 路线图

计划中的 Agent 集成方式：

1. 一个确定性的安装引擎，使用高层 JSON 动作；
2. 一个 MCP server，只暴露 `plan`、`execute`、`status` 和验证工具，
   不提供原始 shell；
3. 一个 `SKILL.md`，要求在破坏性操作前进行磁盘盘点、展示安装计划，并
   获得明确确认。

这些是计划中的工作；当前 ISO 仍然是 live 部署和网络准备环境，而不是
一键式安装器。
