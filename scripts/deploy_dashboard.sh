#!/bin/bash
# Builds the desk dashboard and puts it on the device, over USB SSH if it answers, otherwise as a USB drive.
set -e
cd "$(dirname "$0")/.."
export ZIG_GLOBAL_CACHE_DIR="$PWD/toolchain/cache" ZIG_LOCAL_CACHE_DIR="$PWD/toolchain/cache"
mkdir -p build
toolchain/zig/zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -O2 -s -static -Wall -Wextra src/dashboard.c -lm -o build/dashboard

BIN=(build/dashboard scripts/watchdog.sh scripts/fetch_dash.sh)
DASH=(assets/dash/*.ttf assets/dash/*.raw assets/dash/lessons.txt assets/dash/quotes.txt assets/dash/days.txt assets/dash/notes.txt assets/dash/funny.txt assets/dash/eclipses.txt assets/dash/city.conf assets/dash/keys.conf)
BW=/mnt/us/blackwood
dev() { ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i ssh/blackwood_id_ed25519 root@192.168.15.244 "$@"; }

if ping -c 1 -W 1 192.168.15.244 >/dev/null 2>&1; then
  dev "killall -TERM blackwood dashboard 2>/dev/null; sleep 2; mkdir -p $BW/bin $BW/assets/dash" </dev/null
  for f in "${BIN[@]}"; do dev "cat > $BW/bin/$(basename "$f") && chmod +x $BW/bin/$(basename "$f")" < "$f"; done
  for f in "${DASH[@]}"; do dev "cat > $BW/assets/dash/$(basename "$f")" < "$f"; done
  dev "echo dashboard > $BW/app; sync; nohup sh $BW/bin/watchdog.sh >/dev/null 2>&1 &" </dev/null
  echo "Dashboard installed and started."
elif [ -e /dev/disk/by-label/Kindle ]; then
  DISK=$(readlink -f /dev/disk/by-label/Kindle)
  findmnt "$DISK" >/dev/null || udisksctl mount -b "$DISK" >/dev/null
  MP="$(findmnt -nro TARGET "$DISK" | head -1)/blackwood"
  mkdir -p "$MP/bin" "$MP/assets/dash"
  cp "${BIN[@]}" "$MP/bin/"; cp "${DASH[@]}" "$MP/assets/dash/"
  echo dashboard > "$MP/app"; sync
  echo "Copied. Eject the drive, then type ;log runme in the device's search bar."
else
  echo "Built build/dashboard, but no device is connected."
fi
