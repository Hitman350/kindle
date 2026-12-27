#!/bin/sh
BW=/mnt/us/blackwood
FBINK=/mnt/us/libkh/bin/fbink
LOG="$BW/watchdog.log"
PIDFILE=/tmp/blackwood_watchdog.pid

if [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then
  echo "Watchdog already running (pid $(cat "$PIDFILE"))"
  exit 0
fi
echo $$ > "$PIDFILE"
trap 'rm -f "$PIDFILE"' EXIT

echo "=== WATCHDOG START $(date) ===" >> "$LOG"

# Cleanly pause Amazon UI (RESULT=ok so lab126_gui_monitor stays quiet!) and disable stock screensaver
stop bootactions >> "$LOG" 2>&1 || true; stop lab126_gui >> "$LOG" 2>&1 || true; sleep 1
lipc-set-prop com.lab126.powerd preventScreenSaver 1 >> "$LOG" 2>&1 || true

restore_kindle_ui() {
  REASON="$1"
  echo "$(date +%H:%M:%S) RESTORING KINDLE UI: $REASON" >> "$LOG"
  rm -f /mnt/us/DONT_START_FRAMEWORK
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 >> "$LOG" 2>&1 || true
  if [ -x "$FBINK" ]; then
    "$FBINK" -c -f -m -M "$REASON" >/dev/null 2>&1 || true
  fi
  start x >> "$LOG" 2>&1 || true
  start lab126_gui >> "$LOG" 2>&1 || true
}

CRASH_COUNT=0
WINDOW_START=0

# $BW/app names the program to run: blackwood (default) or dashboard
APP=$(cat "$BW/app" 2>/dev/null || echo blackwood)

while true; do
  "$BW/bin/$APP" "$BW/assets" >> "$LOG" 2>&1
  RC=$?
  NOW=$(date +%s)
  echo "$(date +%H:%M:%S) $APP exited with code $RC" >> "$LOG"

  if [ "$RC" -eq 0 ]; then
    # Clean administrative stop (e.g. update over SSH)
    break
  elif [ "$RC" -eq 42 ]; then
    # Secret gesture or Cellar Iron Key -> return to normal Kindle!
    restore_kindle_ui "Returning to Kindle..."
    break
  else
    # Abnormal crash! Track crashes within 60-second window
    if [ $((NOW - WINDOW_START)) -gt 60 ]; then
      WINDOW_START=$NOW
      CRASH_COUNT=1
    else
      CRASH_COUNT=$((CRASH_COUNT + 1))
    fi
    echo "$(date +%H:%M:%S) Crash $CRASH_COUNT / 3 in window" >> "$LOG"

    if [ "$CRASH_COUNT" -ge 3 ]; then
      restore_kindle_ui "Blackwood Watchdog: 3 crashes -> Starting Kindle"
      break
    fi
    sleep 1
  fi
done
