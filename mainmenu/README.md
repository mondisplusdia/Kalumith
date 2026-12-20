# mainmenu

An ncurses network/proxy setup menu intended to run on `tty1` at boot.

It provides:

- Mandatory root password setup on first run, plus a menu item to change it
- Displays the machine's non-loopback IPv4 addresses on the main screen
- Wi-Fi scan, WPA/WPA2-PSK or open network connection, and DHCP wait
- Supports both predictable `wlp*`/`wl*` names and Marvell `mlan*` names
- Disables Wi-Fi power saving after connecting; uses `networkctl reconfigure`
  to trigger DHCP, and displays `iw dev <iface> link` status if authentication
  fails
- Wired interface selection with automatic DHCP
- HTTP/HTTPS proxy configuration for apt and login shells
- A final root shell on exit (`--shell-on-exit`)

## Build

```bash
make
```

On Ubuntu the build needs `g++` and `libncurses-dev`.

## Runtime integration

The service file is `mainmenu.service`. It runs on `/dev/tty1`, so
`getty@tty1.service` should be disabled. The rootfs must have
`wpa_supplicant`, `iw`, `rfkill`, `iproute2`, `systemd-networkd`,
`systemd-resolved`, `openssh-server`, and `passwd` (`chpasswd`).

The root password is required before the menu can continue. The program
stores it with `/usr/sbin/chpasswd` so it is never placed in a command line.
The deployer SSH policy should allow password authentication, including root
login while the root password is required; see
`/etc/ssh/sshd_config.d/00-kalumith-ssh.conf`.

The program writes:

- `/etc/wpa_supplicant/wpa_supplicant.conf`
- `/run/wpa_supplicant-interface`
- `/etc/deployer/proxy.url`
- `/etc/deployer/proxy.env`
- `/etc/apt/apt.conf.d/99proxy`
- `/etc/profile.d/99-deployer-proxy.sh`

After exiting to the root shell, run `mainmenu` to return to the menu. The
`/etc/profile.d/00-kalumith-mainmenu.sh` profile snippet keeps
`/usr/local/sbin` in `PATH` and exports `MAINMENU`; a
`/usr/local/bin/mainmenu` symlink is also installed. Running it manually does
not use `--shell-on-exit`, so quitting returns to the existing shell.

The UI uses ASCII labels so it renders on the VGA console without a CJK
console font. The Wi-Fi interface is selected automatically by reading
`/sys/class/net`/`iw dev`; the chosen interface is passed to
`wifi.service` via `/run/wpa_supplicant-interface`.

Wi-Fi SSIDs are decoded from `iw`'s `\xNN` escapes before they are written to
`/etc/wpa_supplicant/wpa_supplicant.conf`, so non-ASCII SSIDs work correctly.
WPA3-SAE and 802.1X/enterprise networks are not currently supported.
