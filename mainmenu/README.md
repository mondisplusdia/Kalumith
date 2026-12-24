# mainmenu

An ncurses network/proxy setup menu intended to run on `tty1` at boot.

It provides:

- Mandatory root password setup on first run, plus a menu item to change it
- Displays the machine's non-loopback IPv4 addresses on the main screen
- Displays laptop battery percentage and status from the ACPI/EC battery
  exposed under `/sys/class/power_supply/BAT*`
- Wi-Fi scan, WPA/WPA2-PSK or open network connection, and DHCP wait
- Supports both predictable `wlp*`/`wl*` names and Marvell `mlan*` names
- Disables Wi-Fi power saving after connecting; uses `networkctl reconfigure`
  to trigger DHCP, and displays `iw dev <iface> link` status if authentication
  fails
- Wired interface selection with automatic DHCP
- HTTP/HTTPS proxy configuration for apt and login shells
- An `Agent` entry that runs the Zoncise harness at
  `/opt/zoncise/harness/main` in the current terminal and returns to the menu
  when it exits
- `Poweroff` and `Reboot` entries with a confirmation prompt
- A final root shell on exit (`--shell-on-exit`)

## Build

```bash
make
```

On Ubuntu the build needs `g++` and `libncurses-dev`.

## Runtime integration

The service file is `mainmenu.service`. On Zoncise it starts kmscon on
`/dev/tty1` in login mode and runs `mainmenu --shell-on-exit` as the session
program. `kmsconvt@tty1.service` is masked and the service conflicts with
`getty@tty1.service`, so the menu is the only owner of `tty1`. Other VTs use
kmscon through the `autovt@` alias supplied by the `kmscon` package.

`mainmenu.service` runs `kmscon-dpi-update` as an `ExecStartPre` hook before
starting kmscon. The same hook is installed as a `kmsconvt@` drop-in so other
VTs also get the current display DPI. It derives the DPI from the connected
DRM connector's EDID and updates `font-dpi` in `/etc/kmscon/kmscon.conf`,
keeping `font-size=16`.

If kmscon cannot start, `OnFailure=mainmenu-console.service` runs the menu
directly on the kernel console. `mainmenu-console.service` keeps
`TERM=linux` for that case; kmscon sessions use `TERM=xterm-256color` from
`/etc/kmscon/kmscon.conf`. kmscon's default `reset-env` clears the child
environment, so `mainmenu.service` uses `/usr/bin/env` to restore `HOME`,
`LANG`, `LOGNAME`, `PATH`, and `USER` before starting the menu.

The rootfs must have `wpa_supplicant`, `iw`, `rfkill`, `iproute2`,
`systemd-networkd`, `systemd-resolved`, `openssh-server`, `passwd`
(`chpasswd`), `kmscon`, `fontconfig`, and the LXGW Bright Code font
installed under `/usr/share/fonts/truetype/lxgw-bright-code/`. The `Agent`
entry requires `/opt/zoncise/harness/main`; power actions use
`/usr/sbin/poweroff` and `/usr/sbin/reboot`.

The root password is required before the menu can continue. The program
stores it with `/usr/sbin/chpasswd` so it is never placed in a command line.
The deployer SSH policy should allow password authentication, including root
login while the root password is required; see
`/etc/ssh/sshd_config.d/00-zoncise-ssh.conf`.

The program writes:

- `/etc/wpa_supplicant/wpa_supplicant.conf`
- `/run/wpa_supplicant-interface`
- `/etc/deployer/proxy.url`
- `/etc/deployer/proxy.env`
- `/etc/apt/apt.conf.d/99proxy`
- `/etc/profile.d/99-deployer-proxy.sh`

After exiting to the root shell, run `mainmenu` to return to the menu. The
`/etc/profile.d/00-zoncise-mainmenu.sh` profile snippet keeps
`/usr/local/sbin` in `PATH` and exports `MAINMENU`; a
`/usr/local/bin/mainmenu` symlink is also installed. Running it manually does
not use `--shell-on-exit`, so quitting returns to the existing shell.

The UI uses ASCII labels so it still renders on the VGA console fallback
without a CJK console font. kmscon uses LXGW Bright Code for the main
console. The Wi-Fi interface is selected automatically by reading
`/sys/class/net`/`iw dev`; the chosen interface is passed to
`wifi.service` via `/run/wpa_supplicant-interface`.

Wi-Fi SSIDs are decoded from `iw`'s `\xNN` escapes before they are written to
`/etc/wpa_supplicant/wpa_supplicant.conf`, so non-ASCII SSIDs work correctly.
WPA3-SAE and 802.1X/enterprise networks are not currently supported.
