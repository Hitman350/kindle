#!/bin/bash
# Compiles src/blackwood.c using the local Zig ARMv7 soft-float toolchain on New Volume3
# and deploys to the Kindle either over SSH (192.168.15.244) or over USB Mass Storage (/media/*/Kindle).
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TC="$ROOT/toolchain"
export ZIG_GLOBAL_CACHE_DIR="$TC/cache"
export ZIG_LOCAL_CACHE_DIR="$TC/cache"

echo "[1/2] Compiling Blackwood OS (ARMv7 soft-float static)..."
mkdir -p "$ROOT/build"
"$TC/zig/zig" cc -target arm-linux-musleabi -mcpu=cortex_a9 -O2 -static -Wall -Wextra \
  "$ROOT/src/blackwood.c" -lm -o "$ROOT/build/blackwood"
ls -lh "$ROOT/build/blackwood"

KEY="$ROOT/ssh/blackwood_id_ed25519"
if ping -c 1 -W 1 192.168.15.244 >/dev/null 2>&1; then
  echo "[2/2] Kindle reachable over USB SSH (192.168.15.244) — deploying & restarting..."
  SSH="ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -i \"$KEY\" root@192.168.15.244"
  eval $SSH "'killall -TERM blackwood 2>/dev/null || true; sleep 1'"
  cat "$ROOT/build/blackwood" | eval $SSH "'cat > /mnt/us/blackwood/bin/blackwood && chmod +x /mnt/us/blackwood/bin/blackwood'"
  cat "$ROOT/build/dropbearmulti" | eval $SSH "'cat > /mnt/us/blackwood/bin/dropbearmulti && chmod +x /mnt/us/blackwood/bin/dropbearmulti'"
  cat "$ROOT/scripts/watchdog.sh" | eval $SSH "'cat > /mnt/us/blackwood/bin/watchdog.sh && chmod +x /mnt/us/blackwood/bin/watchdog.sh'"
  cat "$ROOT/scripts/usbnet.sh" | eval $SSH "'cat > /mnt/us/blackwood/bin/usbnet.sh && chmod +x /mnt/us/blackwood/bin/usbnet.sh'"
  eval $SSH "'nohup /bin/sh /mnt/us/blackwood/bin/watchdog.sh >/dev/null 2>&1 &'"
  echo "Deployed and launched over SSH!"
elif [ -e /dev/disk/by-label/Kindle ]; then
  MP=$(findmnt -nro TARGET "$(readlink -f /dev/disk/by-label/Kindle)" | head -1)
  [ -z "$MP" ] && udisksctl mount -b /dev/disk/by-label/Kindle >/dev/null
  MP=$(findmnt -nro TARGET "$(readlink -f /dev/disk/by-label/Kindle)" | head -1)
  echo "[2/2] Kindle mounted as USB drive at $MP — copying updated binaries & scripts..."
  mkdir -p "$MP/blackwood/bin" "$MP/blackwood/assets"
  cp "$ROOT/build/blackwood" "$ROOT/build/dropbearmulti" "$MP/blackwood/bin/"
  cp "$ROOT/scripts/watchdog.sh" "$ROOT/scripts/usbnet.sh" "$ROOT/scripts/scan_estates.sh" "$ROOT/scripts/ask_ai.sh" "$MP/blackwood/bin/"
  cp "$ROOT/assets/"*.raw "$MP/blackwood/assets/"
  sync
  echo "Copied to $MP! Safely eject and run ';log runme' on the Kindle."
else
  echo "[2/2] Build succeeded ($ROOT/build/blackwood). Connect Kindle via USB (or ';un' for SSH) and re-run to deploy."
fi
