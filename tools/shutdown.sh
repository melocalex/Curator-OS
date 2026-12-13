#!/bin/sh
# Curator OS — Bulletproof Hardware Shutdown for R36HD / R36SX (HiChip HC16xx)
# 1. Flush RTC clock and stop background helpers safely
# 2. Try native curator_poweroff (clean cubevol long-press + direct GPIO power-pin cut + halt)
# 3. Fallback to stock powergpio + kernel poweroff if curator_poweroff is missing

TIME_FILE=/mnt/sdcard/cubegm/time_save.txt
NOW_CLK=$(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null)
YR=$(printf '%s' "$NOW_CLK" | cut -c1-4)
case "$YR" in ''|*[!0-9]*) YR=0 ;; esac
if [ "$YR" -ge 2026 ]; then
    printf '%s\n' "$NOW_CLK" > "$TIME_FILE.tmp" 2>/dev/null && mv -f "$TIME_FILE.tmp" "$TIME_FILE" 2>/dev/null
fi

# Stop optional background helpers so SD can flush cleanly
killall curator_hotkeyd 2>/dev/null
[ -f /tmp/usb_live_bridge.sh ] && /bin/sh /tmp/usb_live_bridge.sh stop >/dev/null 2>&1

sync
sync

if [ -x /mnt/sdcard/cubegm/curator_poweroff ]; then
    cp /mnt/sdcard/cubegm/curator_poweroff /tmp/curator_poweroff 2>/dev/null
    chmod 755 /tmp/curator_poweroff 2>/dev/null
    if [ -x /tmp/curator_poweroff ]; then
        exec /tmp/curator_poweroff
    fi
    exec /mnt/sdcard/cubegm/curator_poweroff
fi

if [ -x /mnt/sdcard/cubegm/powergpio ]; then
    /mnt/sdcard/cubegm/powergpio
fi

sync
poweroff -f 2>/dev/null || halt -f 2>/dev/null
exit 0
