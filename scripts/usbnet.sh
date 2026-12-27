#!/bin/sh
# Runs ON THE KINDLE at /mnt/us/blackwood/bin/usbnet.sh
# Toggles between USB Mass Storage and USB Ethernet + Dropbear SSH (192.168.15.244)
ACTION="${1:-start}"
FBINK=/mnt/us/libkh/bin/fbink
BW=/mnt/us/blackwood
LOG="$BW/usbnet.log"

say() {
  echo "$(date +%H:%M:%S) $1" >> "$LOG"
  if [ -x "$FBINK" ]; then
    "$FBINK" -y 2 -m "$1" >/dev/null 2>&1
  fi
}

setup_ssh_env() {
  mkdir -p /tmp/bw_bin /tmp/bw_ssh /tmp/root/.ssh /var/lib/misc
  for prog in dropbear dropbearkey dbclient scp; do
    ln -sf "$BW/bin/dropbearmulti" "/tmp/bw_bin/$prog"
  done
  if [ ! -f "$BW/ssh/dropbear_ed25519_host_key" ]; then
    /tmp/bw_bin/dropbearkey -t ed25519 -f /tmp/bw_ssh/host_key >/dev/null 2>&1
    cp /tmp/bw_ssh/host_key "$BW/ssh/dropbear_ed25519_host_key"
  else
    cp "$BW/ssh/dropbear_ed25519_host_key" /tmp/bw_ssh/host_key
  fi
  chmod 600 /tmp/bw_ssh/host_key
  cp "$BW/ssh/authorized_keys" /tmp/root/.ssh/authorized_keys
  chown -R 0:0 /tmp/root
  chmod 700 /tmp/root /tmp/root/.ssh
  chmod 600 /tmp/root/.ssh/authorized_keys
}

start_usbnet() {
  echo "=== START USBNET $(date) ===" >> "$LOG"
  setup_ssh_env

  if ! [ -e /sys/class/net/usb0 ]; then
    lipc-set-prop -i -- com.lab126.volumd useUsbForNetwork 1 >> "$LOG" 2>&1 || true
    lipc-send-event -r 3 -d 2 com.lab126.hal usbUnconfigured >> "$LOG" 2>&1 || true
    lipc-send-event -r 3 -d 2 com.lab126.hal usbPlugOut >> "$LOG" 2>&1 || true
    i=0
    while [ ! -e /sys/class/net/usb0 ] && [ "$i" -lt 8 ]; do
      sleep 1
      i=$((i + 1))
    done
    if [ ! -e /sys/class/net/usb0 ]; then
      rmmod g_file_storage >> "$LOG" 2>&1 || true
      insmod /lib/modules/3.0.35-lab126/kernel/drivers/usb/gadget/g_ether.ko host_addr=ee:49:00:15:02:01 dev_addr=ee:49:00:15:02:44 >> "$LOG" 2>&1 || modprobe g_ether >> "$LOG" 2>&1 || true
      sleep 2
    fi
  fi

  if [ -e /sys/class/net/usb0 ]; then
    ifconfig usb0 192.168.15.244 netmask 255.255.255.0 up >> "$LOG" 2>&1 || true
    cat > /tmp/bw_ssh/udhcpd.conf << 'DHCP'
start 192.168.15.201
end 192.168.15.205
interface usb0
max_leases 5
lease_file /tmp/bw_ssh/udhcpd.leases
pidfile /tmp/bw_ssh/udhcpd.pid
option subnet 255.255.255.0
option lease 86400
DHCP
    : > /tmp/bw_ssh/udhcpd.leases
    [ -f /tmp/bw_ssh/udhcpd.pid ] && kill "$(cat /tmp/bw_ssh/udhcpd.pid)" 2>/dev/null || true
    /usr/sbin/udhcpd -S /tmp/bw_ssh/udhcpd.conf >> "$LOG" 2>&1 || true
  fi

  iptables -C INPUT -i usb0 -p tcp --dport 22 -j ACCEPT 2>/dev/null || iptables -I INPUT -i usb0 -p tcp --dport 22 -j ACCEPT 2>/dev/null || true
  iptables -C INPUT -i wlan0 -p tcp --dport 22 -j ACCEPT 2>/dev/null || iptables -I INPUT -i wlan0 -p tcp --dport 22 -j ACCEPT 2>/dev/null || true

  if [ -f /tmp/bw_ssh/dropbear.pid ] && kill -0 "$(cat /tmp/bw_ssh/dropbear.pid)" 2>/dev/null; then
    echo "dropbear already running" >> "$LOG"
  else
    rm -f /tmp/bw_ssh/dropbear.pid
    /tmp/bw_bin/dropbear -r /tmp/bw_ssh/host_key -p 22 -P /tmp/bw_ssh/dropbear.pid >> "$LOG" 2>&1
  fi

  say "SSH READY: 192.168.15.244 (;uns for USB drive)"
}

stop_usbnet() {
  echo "=== STOP USBNET $(date) ===" >> "$LOG"
  [ -f /tmp/bw_ssh/dropbear.pid ] && kill "$(cat /tmp/bw_ssh/dropbear.pid)" 2>/dev/null || true
  [ -f /tmp/bw_ssh/udhcpd.pid ] && kill "$(cat /tmp/bw_ssh/udhcpd.pid)" 2>/dev/null || true
  rm -f /tmp/bw_ssh/dropbear.pid /tmp/bw_ssh/udhcpd.pid
  ifconfig usb0 down 2>/dev/null || true
  lipc-set-prop -i -- com.lab126.volumd useUsbForNetwork 0 >> "$LOG" 2>&1 || true
  lipc-send-event -r 3 -d 2 com.lab126.hal usbUnconfigured >> "$LOG" 2>&1 || true
  lipc-send-event -r 3 -d 2 com.lab126.hal usbPlugOut >> "$LOG" 2>&1 || true
  sleep 2
  if lsmod | grep -q g_ether; then
    rmmod g_ether >> "$LOG" 2>&1 || true
    modprobe g_file_storage >> "$LOG" 2>&1 || true
  fi
  say "USB STORAGE MODE RESTORED (;un for SSH)"
}

case "$ACTION" in
  start|on) start_usbnet ;;
  stop|off|usbms) stop_usbnet ;;
  toggle)
    if lsmod | grep -q g_ether; then stop_usbnet; else start_usbnet; fi
    ;;
  *) start_usbnet ;;
esac
