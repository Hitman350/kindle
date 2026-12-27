#!/bin/sh
# Count nearby Wi-Fi networks -> neighbouring estate houses with lit windows!
mkdir -p /mnt/us/blackwood/state
N=$(iwlist wlan0 scan 2>/dev/null | grep -c "ESSID:" || true)
if [ -z "$N" ] || [ "$N" -le 0 ]; then
  # If radio is in airplane mode, check cached wpa scan or keep existing count
  N=$(wpa_cli -i wlan0 scan_results 2>/dev/null | tail -n +3 | wc -l || echo 3)
fi
[ "$N" -le 0 ] && N=3
[ "$N" -gt 8 ] && N=8
echo "$N" > /mnt/us/blackwood/state/wifi_houses.txt
