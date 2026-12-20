#!/bin/bash
set -euo pipefail

CONF=/etc/wpa_supplicant/wpa_supplicant.conf
IFACE_FILE=/run/wpa_supplicant-interface
rfkill unblock wifi 2>/dev/null || true

[[ -s "$CONF" ]] || { echo "no Wi-Fi config"; exit 0; }

iface=""
if [[ -s "$IFACE_FILE" ]]; then
  iface=$(tr -d '[:space:]' < "$IFACE_FILE")
fi

if [[ -n "$iface" ]]; then
  for _ in $(seq 1 30); do
    [[ -e "/sys/class/net/$iface" ]] && break
    sleep 1
  done
else
  for _ in $(seq 1 30); do
    for net in /sys/class/net/wl* /sys/class/net/mlan*; do
      [[ -e "$net" ]] || continue
      iface=${net##*/}
      break
    done
    [[ -n "$iface" ]] && break
    sleep 1
  done
fi
[[ -n "$iface" ]] || { echo "no Wi-Fi interface"; exit 0; }

# Power saving makes Marvell and other wireless drivers extremely slow.
# Keep the interface in performance mode while this service is running.
/usr/sbin/iw dev "$iface" set power_save off 2>/dev/null || true
(
  while true; do
    /usr/sbin/iw dev "$iface" set power_save off 2>/dev/null || true
    sleep 5
  done
) &

exec /usr/sbin/wpa_supplicant -D nl80211 -i "$iface" -c "$CONF"
