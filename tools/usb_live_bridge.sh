#!/bin/sh
# usb_live_bridge.sh - Starts/stops Curator OS Direct USB-C Live Bridge!
# Uses curator_mac_usb.ko (binds MacBook 05ac:1905 AppleUSBDeviceNCM in USB Host mode)
# + curator_usb_bridge --ncm /dev/mac_usb -> 480 Mbps Ethernet/UDP (169.254.99.2:7777)
# directly over a standard USB-C <-> USB-C cable (NO USB-A adapter needed, SD stays mounted!).

set -u

ACTION="${1:-start}"
SYS_ROOT=/sys
ROLE_PATH="$SYS_ROOT/devices/platform/soc/18844000.usb/musb-hdrc.0.auto/mode"
MOD_KO="/mnt/sdcard/cubegm/modules/$(uname -r)/curator_mac_usb.ko"
SD_BIN="/mnt/sdcard/cubegm/curator_usb_bridge"
TMP_BIN="/tmp/curator_usb_bridge"
PID_FILE="/tmp/curator_usb_bridge.pid"
STATE_FILE="/tmp/curator_usb_state"
LOG_FILE="/tmp/curator_usb_bridge.log"
SD_LOG="/mnt/sdcard/cubegm/logs/usb_live.log"

log() {
    line="$(date '+%H:%M:%S' 2>/dev/null || echo 00:00:00) [usb_live] $*"
    printf '%s\n' "$line" >> "$LOG_FILE" 2>/dev/null || true
    printf '%s\n' "$line" >> "$SD_LOG" 2>/dev/null || true
}

stop_bridge() {
    if [ -f "$PID_FILE" ]; then
        pid=$(cat "$PID_FILE" 2>/dev/null || true)
        if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
            kill -TERM "$pid" 2>/dev/null || true
            sleep 0.2
            kill -9 "$pid" 2>/dev/null || true
        fi
        rm -f "$PID_FILE"
    fi
    killall -q curator_usb_bridge 2>/dev/null || true
    printf 'off\n' > "$STATE_FILE"
    log "stopped"
}

start_bridge() {
    if [ -f "$PID_FILE" ]; then
        pid=$(cat "$PID_FILE" 2>/dev/null || true)
        if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null && [ -c /dev/mac_usb ]; then
            log "already running pid=$pid"
            exit 0
        fi
    fi

    [ "$(id -u)" = 0 ] || { log "ERROR not root"; exit 1; }
    [ -f "$SD_BIN" ] || { log "ERROR missing $SD_BIN"; exit 1; }
    [ -f "$MOD_KO" ] || { log "ERROR missing $MOD_KO"; exit 1; }

    # Ensure usb#0 is in host mode (so direct USB-C <-> USB-C sees MacBook 05ac:1905!)
    if [ -e "$ROLE_PATH" ]; then
        cur_role=$(cat "$ROLE_PATH" 2>/dev/null || echo unknown)
        log "usb0 role=$cur_role"
        if [ "$cur_role" != "a_host" ] && [ "$cur_role" != "b_host" ] && [ "$cur_role" != "host" ]; then
            printf 'host\n' > "$ROLE_PATH" 2>> "$LOG_FILE" || true
            sleep 0.3
        fi
    fi

    # Load curator_mac_usb.ko (once per boot; idempotent!)
    if ! grep -q '^curator_mac_usb ' /proc/modules 2>/dev/null; then
        cp "$MOD_KO" /tmp/curator_mac_usb.ko 2>/dev/null || true
        if insmod /tmp/curator_mac_usb.ko >> "$LOG_FILE" 2>&1; then
            log "insmod curator_mac_usb.ko OK"
        else
            log "ERROR insmod curator_mac_usb.ko failed: $(dmesg 2>/dev/null | tail -n 5 | tr '\n' '|')"
            printf 'error\n' > "$STATE_FILE"
            exit 1
        fi
    fi

    # Wait up to 2s for /dev/mac_usb (or mknod from /sys/class/misc/mac_usb/dev if devtmpfs skipped it)
    n=0
    while [ "$n" -lt 20 ] && [ ! -c /dev/mac_usb ]; do
        if [ -r /sys/class/misc/mac_usb/dev ]; then
            majmin=$(cat /sys/class/misc/mac_usb/dev 2>/dev/null || true)
            maj=${majmin%:*}
            min=${majmin#*:}
            [ -n "$maj" ] && [ -n "$min" ] && mknod /dev/mac_usb c "$maj" "$min" 2>/dev/null || true
        fi
        sleep 0.1
        n=$((n + 1))
    done

    if [ ! -c /dev/mac_usb ]; then
        log "ERROR /dev/mac_usb missing"
        printf 'error\n' > "$STATE_FILE"
        exit 1
    fi

    # Copy bridge daemon to tmpfs so /mnt/sdcard is NEVER pinned
    cp "$SD_BIN" "$TMP_BIN" 2>/dev/null || { log "ERROR copy bin"; exit 1; }
    chmod 755 "$TMP_BIN" 2>/dev/null || true

    printf 'ready\n' > "$STATE_FILE"
    (cd / && "$TMP_BIN" --ncm /dev/mac_usb >> "$LOG_FILE" 2>&1) &
    echo "$!" > "$PID_FILE"
    log "started pid=$(cat "$PID_FILE") dev=$(ls -l /dev/mac_usb 2>&1)"
    dmesg 2>/dev/null | grep -iE 'curator_mac_usb|05ac|1905' | tail -n 6 >> "$SD_LOG" 2>/dev/null || true
}

case "$ACTION" in
    start)   start_bridge ;;
    stop)    stop_bridge ;;
    restart) stop_bridge; sleep 0.2; start_bridge ;;
    status)  cat "$STATE_FILE" 2>/dev/null || echo off ;;
    *) echo "Usage: $0 {start|stop|restart|status}" >&2; exit 1 ;;
esac
