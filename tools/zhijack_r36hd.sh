#!/bin/sh
# zhijack.sh for r36sx (Curator OS v5.0 — with 24h rotating hardware & gameplay telemetry)
#
# Reached via stock boot: rkgame (verified, untouched) -> setting.xml autorun ->
# libemu_tfhijack.so forks this script (rkgame stays alive, keeping the
# cubevol gpio -> /tmp/joy_key input pipeline up). Everything device-specific
# is HARDCODED below — no runtime device detection. /tmp/tfdevice.env is still
# written because picoarch and the standalone frontends (pcsx4all, lgpt,
# pico286) read it.
mkdir /tmp/zhijack.lock 2>/dev/null || exit 0

# Never inherit the stock launcher's SD-card working directory. USB mode
# must unmount /mnt/sdcard before exporting its block device; a shell (or
# child launcher) whose cwd is on that filesystem makes umount fail with
# EBUSY even after the UI has exited.
cd / || exit 1

# Re-exec the launcher from RAM. BusyBox ash keeps the file descriptor for
# the script it is interpreting; if this remains the SD copy, USB mode cannot
# unmount the card even after all child processes exit.
if [ "${TF_ZHIJACK_RAM:-0}" != 1 ]; then
    cp "$0" /tmp/treefrog-zhijack.sh 2>/dev/null || exit 1
    chmod 700 /tmp/treefrog-zhijack.sh 2>/dev/null || exit 1
    rm -rf /tmp/zhijack.lock 2>/dev/null
    TF_ZHIJACK_RAM=1 exec /bin/sh /tmp/treefrog-zhijack.sh
    exit 1
fi

# ---- 24-Hour Rotating Hardware, App & Gameplay Logger (USB-mode safe) ----
# Never holds open FDs on /mnt/sdcard across child execution; flushes discrete
# records to /mnt/sdcard/cubegm/logs/history/ and auto-prunes anything > 24h.
LOG_DIR=/mnt/sdcard/cubegm/logs
HIST_DIR=$LOG_DIR/history
LOG=$LOG_DIR/zhijack.log
LOG_LIMIT=262144
HIST_FILE_LIMIT=262144
mkdir -p "$LOG_DIR" "$HIST_DIR"
mv "$LOG" "$LOG.prev" 2>/dev/null
: > "$LOG"

prune_24h_logs() {
    # Primary: delete any log older than 1440 minutes (24 hours) when BusyBox find supports -mmin
    find "$HIST_DIR" -type f -name '*.log' -mmin +1440 -exec rm -f {} \; 2>/dev/null
    # Fallback / RTC-frozen guard: keep at most the newest 36 log files (~24 hourly + 12 crashes)
    COUNT=0
    for f in $(ls -1t "$HIST_DIR"/*.log 2>/dev/null); do
        COUNT=$((COUNT + 1))
        [ "$COUNT" -gt 36 ] && rm -f "$f" 2>/dev/null
    done
}

log_event() {
    TS=$(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null)
    HR=$(date '+%Y%m%d_%H' 2>/dev/null)
    [ -z "$HR" ] && HR="nortc"
    LINE="$TS $*"

    LOG_SIZE=$(wc -c < "$LOG" 2>/dev/null)
    if [ -n "$LOG_SIZE" ] && [ "$LOG_SIZE" -lt "$LOG_LIMIT" ]; then
        LOG_REMAINING=$((LOG_LIMIT - LOG_SIZE))
        printf '%s\n' "$LINE" | head -c "$LOG_REMAINING" >> "$LOG" 2>/dev/null
    fi

    HFILE="$HIST_DIR/session_${HR}.log"
    HSIZE=$(wc -c < "$HFILE" 2>/dev/null || echo 0)
    if [ -z "$HSIZE" ] || [ "$HSIZE" -lt "$HIST_FILE_LIMIT" ]; then
        printf '%s\n' "$LINE" >> "$HFILE" 2>/dev/null
    fi
}

save_crash_bundle() {
    # Args: $1=kind $2=target $3=rc $4=elapsed_s
    STAMP=$(date '+%Y%m%d_%H%M%S' 2>/dev/null || echo "nortc")
    CFILE="$HIST_DIR/crash_${1}_${STAMP}.log"
    mkdir -p "$HIST_DIR"
    {
        echo "=== CURATOR OS CRASH/FAILURE REPORT ==="
        echo "time=$(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null)"
        echo "kind=$1 target=$2 rc=$3 elapsed=${4}s"
        echo "--- target stat ---"
        ls -la "$2" 2>&1
        echo "--- memory ---"
        free -m 2>&1
        echo "--- /tmp/treefrog_ui.log (tail 32KB) ---"
        tail -c 32768 /tmp/treefrog_ui.log 2>/dev/null
        echo ""
        echo "--- dmesg (tail 30 lines) ---"
        dmesg 2>/dev/null | tail -n 30
    } > "$CFILE" 2>/dev/null
    sync
    log_event "CRASH_SAVED file=$CFILE kind=$1 rc=$3 elapsed=${4}s target=$2"
}

record_playtime() {
    # Args: $1=rom_path $2=elapsed_secs
    [ -z "$1" ] && return
    [ -z "$2" ] || [ "$2" -lt 5 ] && return
    PT_FILE=/mnt/sdcard/frogui/curator/playtime.tsv
    mkdir -p /mnt/sdcard/frogui/curator
    ROM_BASE=$(basename "$1")
    NOW_EP=$(date +%s 2>/dev/null || echo 0)
    PREV_SECS=0
    PREV_SESS=0
    if [ -f "$PT_FILE" ]; then
        OLD_LINE=$(awk -F'\t' -v k="$ROM_BASE" '$1==k {print $2" "$4; exit}' "$PT_FILE" 2>/dev/null)
        if [ -n "$OLD_LINE" ]; then
            PREV_SECS=$(echo "$OLD_LINE" | awk '{print $1}')
            PREV_SESS=$(echo "$OLD_LINE" | awk '{print $2}')
        fi
    fi
    case "$PREV_SECS" in ''|*[!0-9]*) PREV_SECS=0 ;; esac
    case "$PREV_SESS" in ''|*[!0-9]*) PREV_SESS=0 ;; esac
    NEW_SECS=$((PREV_SECS + $2))
    NEW_SESS=$((PREV_SESS + 1))
    {
        printf '%s\t%s\t%s\t%s\n' "$ROM_BASE" "$NEW_SECS" "$NOW_EP" "$NEW_SESS"
        if [ -f "$PT_FILE" ]; then
            awk -F'\t' -v k="$ROM_BASE" '$1!=k {print}' "$PT_FILE" 2>/dev/null
        fi
    } > "$PT_FILE.tmp" 2>/dev/null && sync && mv -f "$PT_FILE.tmp" "$PT_FILE" 2>/dev/null
    # The temp file must sit on the SD card next to its target: `mv` from /tmp (tmpfs) to the card
    # is a copy that truncates the target first, so a power cut there would erase all play time.
    log_event "PLAYTIME_SAVED rom=$ROM_BASE added=${2}s total=${NEW_SECS}s sessions=$NEW_SESS"
}

save_clock_atomic() {
    NOW_CLK=$(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null)
    YR=$(printf '%s' "$NOW_CLK" | cut -c1-4)
    case "$YR" in ''|*[!0-9]*) YR=0 ;; esac
    if [ "$YR" -ge 2026 ]; then
        # Same-filesystem temp + rename; a cross-filesystem `mv` from /tmp is a truncating copy.
        printf '%s\n' "$NOW_CLK" > "$TIME_FILE_REG.tmp" 2>/dev/null && mv "$TIME_FILE_REG.tmp" "$TIME_FILE_REG" 2>/dev/null
    fi
}

# 1. Restore Fake RTC FIRST (before pruning or writing any log!) so boot records get real timestamps
#    and are NEVER clamped to 1980 or pruned on boot!
TIME_FILE_REG=/mnt/sdcard/cubegm/time_save.txt
LAST_SAVED_CLK=""
if [ -s "$TIME_FILE_REG" ]; then
    LAST_SAVED_CLK=$(head -n 1 "$TIME_FILE_REG" 2>/dev/null)
    SAVED_YR=$(printf '%s' "$LAST_SAVED_CLK" | cut -c1-4)
    case "$SAVED_YR" in ''|*[!0-9]*) SAVED_YR=0 ;; esac
    if [ "$SAVED_YR" -ge 2026 ] && date -s "$LAST_SAVED_CLK" >/dev/null 2>&1; then
        RTC_STATUS="Fake RTC restored from SD: $LAST_SAVED_CLK"
    else
        INIT_CLK_BASE="2026-10-10 12:00:00"
        date -s "$INIT_CLK_BASE" >/dev/null 2>&1
        save_clock_atomic
        RTC_STATUS="Fake RTC repaired corrupted/empty file to baseline: $INIT_CLK_BASE"
    fi
else
    INIT_CLK_BASE="2026-10-10 12:00:00"
    date -s "$INIT_CLK_BASE" >/dev/null 2>&1
    save_clock_atomic
    RTC_STATUS="Fake RTC initialized to baseline: $INIT_CLK_BASE"
fi

# 2. NOW prune logs > 24h (using restored clock) and log the boot banner + RAM + SD!
prune_24h_logs
log_event "=== zhijack boot [r36sx / Curator OS v5.5] pid=$$ ==="
log_event "$RTC_STATUS"
log_event "RAM check: $(free -m 2>/dev/null | tr '\n' '; ')"
log_event "SD check: $(df -h /mnt/sdcard 2>/dev/null | tail -n 1)"
sync

# Advance the saved clock once per launcher boot.
RTC_BUMP_MIN=$(sed -n 's/^rtc_bump_minutes=//p' /mnt/sdcard/frogui/settings.txt 2>/dev/null | head -n 1)
case "$RTC_BUMP_MIN" in ''|*[!0-9]*) RTC_BUMP_MIN=0 ;; esac
[ "$RTC_BUMP_MIN" -le 1440 ] || RTC_BUMP_MIN=1440
if [ "$RTC_BUMP_MIN" -gt 0 ]; then
    RTC_EPOCH=$(date -d "$LAST_SAVED_CLK" +%s 2>/dev/null || echo 0)
    case "$RTC_EPOCH" in ''|*[!0-9]*) RTC_EPOCH=0 ;; esac
    if [ "$RTC_EPOCH" -gt 0 ]; then
        RTC_TARGET=$((RTC_EPOCH + RTC_BUMP_MIN * 60))
        if date -s "@$RTC_TARGET" >/dev/null 2>&1; then
            date '+%Y-%m-%d %H:%M:%S' 2>/dev/null > "$TIME_FILE_REG"
            log_event "Fake RTC bumped $RTC_BUMP_MIN minutes on boot"
            sync
        else
            log_event "Fake RTC boot bump failed"
        fi
    else
        log_event "Fake RTC boot bump skipped; saved timestamp is invalid"
    fi
fi

# Re-run 24h prune now that Fake RTC is restored!
prune_24h_logs

# Offline updates: users drop the official update.zip into the SD-card root.
if [ -f /mnt/sdcard/cubegm/tfupdate.sh ]; then
    cp /mnt/sdcard/cubegm/tfupdate.sh /tmp/tfupdate.sh 2>/dev/null
    if [ -f /tmp/tfupdate.sh ]; then
        sh /tmp/tfupdate.sh r36sx
        UPDATE_RC=$?
        if [ "$UPDATE_RC" = 10 ]; then
            log_event "offline update installed; restarting launcher"
            rm -rf /tmp/zhijack.lock
            exec /mnt/sdcard/cubegm/zhijack.sh
            exit 1
        elif [ "$UPDATE_RC" != 0 ]; then
            log_event "offline update failed rc=$UPDATE_RC; continuing current version"
        fi
    fi
fi

# Freeze icube (the respawner), THEN kill rkgame.
kill -STOP $(pidof icube) 2>/dev/null
killall rkgame 2>/dev/null
log_event "icube frozen, rkgame killed"

cat > /tmp/tfdevice.env <<EOF
TF_DEVICE=R36SX
TF_PANEL_W=640
TF_PANEL_H=480
TF_UI_SCALE=150
TF_ASPECT_NUM=4
TF_ASPECT_DEN=3
TF_ROTATE=0
TF_PRESENT=fbwrite
TF_DRIVER=/mnt/sdcard/cubegm/driver_r36sx.so
EOF
export TF_DEVICE=R36SX TF_PANEL_W=640 TF_PANEL_H=480 TF_UI_SCALE=150

if [ "$TF_DEVICE" = SF3000 ] && [ -f /mnt/sdcard/cubegm/driver_sf3500.so ] && \
   [ "$(head -c4 /mnt/sdcard/cubegm/driver.so 2>/dev/null)" != "$(printf '\177ELF')" ]; then
    sed -i -e 's/^TF_DEVICE=.*/TF_DEVICE=SF3500/' \
           -e 's|^TF_DRIVER=.*|TF_DRIVER=/mnt/sdcard/cubegm/driver_sf3500.so|' /tmp/tfdevice.env
    export TF_DEVICE=SF3500
    log_event "SF3000 with encrypted (SF3500-class) driver detected; using driver_sf3500.so"
fi

# R36SX driver self-selection.
DRV_SAFE=/mnt/sdcard/cubegm/driver_r36sx27.so
DRV_FLAG=/mnt/sdcard/cubegm/driver27.flag
SIGBUS_N=0
if [ -f "$DRV_FLAG" ] && [ -f "$DRV_SAFE" ]; then
    sed -i "s|^TF_DRIVER=.*|TF_DRIVER=$DRV_SAFE|" /tmp/tfdevice.env
    log_event "driver: SAFE variant (previous boots hit SIGBUS)"
fi

log_event "processes at boot: $(ps 2>&1 | tr '\n' '; ')"
sync

export LD_LIBRARY_PATH=/mnt/sdcard/cubegm/lib:/mnt/sdcard/cubegm/usr/lib:$LD_LIBRARY_PATH

# CPU: force max-performance governor (helps every emulator).
for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    [ -w "$g" ] && echo performance > "$g" 2>/dev/null
done
for c in /sys/devices/system/cpu/cpu*/cpufreq; do
    mx=$(cat "$c/cpuinfo_max_freq" 2>/dev/null)
    [ -n "$mx" ] && [ -w "$c/scaling_min_freq" ] && echo "$mx" > "$c/scaling_min_freq" 2>/dev/null
done
for c in /sys/devices/system/cpu/cpu*/cpufreq; do
    log_event "$c governor=$(cat "$c/scaling_governor" 2>/dev/null) cur=$(cat "$c/scaling_cur_freq" 2>/dev/null) max=$(cat "$c/cpuinfo_max_freq" 2>/dev/null)"
done

# Input: cubevol (reads gpio -> /tmp/joy_key shm) must be up; picoarch reads the shm.
pidof cubevol >/dev/null 2>&1 || { [ -x /usr/bin/cubevol ] && /usr/bin/cubevol & }
sleep 0.5

TF_NOSLEEP_ADDRS="0x406d24:0xac62bb18 0x40701c:0xae02bb18 0x406b50:0xac44bb18 0x406d84:0xac62bcc8 0x407088:0xae02bcc8 0x406bb0:0xac44bcc8"
if [ -n "$TF_NOSLEEP_ADDRS" ] && grep -q '^disable_sleep=on' /mnt/sdcard/frogui/settings.txt 2>/dev/null; then
    echo 0 > /proc/sys/kernel/yama/ptrace_scope 2>/dev/null
    [ -f /mnt/sdcard/cubegm/nosleep ] && /mnt/sdcard/cubegm/nosleep -w $TF_NOSLEEP_ADDRS >/dev/null 2>&1 &
fi

PICOARCH=/mnt/sdcard/cubegm/picoarch
PICOARCH_HI=/mnt/sdcard/cubegm/picoarch_hi
FROGUI_CORE=/mnt/sdcard/cubegm/cores/frogui_libretro.so
LAUNCH=/mnt/sdcard/cubegm/frogui_launch.txt

process_running() {
    [ -r "/proc/$1/status" ] || return 1
    kill -0 "$1" 2>/dev/null || return 1
    ! grep -q '^State:[[:space:]]*Z' "/proc/$1/status"
}

ITER=0
LAUNCH_PENDING=0
UI_CRASH_STREAK=0

# Plugged-in USB Debug Hook: if /mnt/sdcard/cubegm/debug_exec.sh exists (dropped over USB),
# execute it once, save output to /mnt/sdcard/cubegm/logs/debug_exec.log, and mark .done.
run_usb_debug_hook() {
    DBG_SH=/mnt/sdcard/cubegm/debug_exec.sh
    [ -f "$DBG_SH" ] || return 0
    cp "$DBG_SH" /tmp/curator_debug_exec.sh 2>/dev/null || return 0
    mv -f "$DBG_SH" /mnt/sdcard/cubegm/debug_exec.done 2>/dev/null || rm -f "$DBG_SH"
    log_event "USB_DEBUG_EXEC start"
    {
        echo "=== USB DEBUG EXEC $(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null) ==="
        /bin/sh /tmp/curator_debug_exec.sh 2>&1
        echo "=== EXIT rc=$? ==="
    } > /mnt/sdcard/cubegm/logs/debug_exec.log 2>&1
    rm -f /tmp/curator_debug_exec.sh
    sync
    log_event "USB_DEBUG_EXEC done"
}
run_usb_debug_hook

# Live USB Bridge (Mac Mirror + Remote Control over /dev/mtp_usb, SD stays mounted!)
# Auto-starts on boot when /mnt/sdcard/frogui/curator/usb_live_boot exists.
if [ -f /mnt/sdcard/cubegm/usb_live_bridge.sh ]; then
    cp /mnt/sdcard/cubegm/usb_live_bridge.sh /tmp/usb_live_bridge.sh 2>/dev/null
    chmod 755 /tmp/usb_live_bridge.sh 2>/dev/null
    if [ -f /mnt/sdcard/frogui/curator/usb_live_boot ]; then
        /bin/sh /tmp/usb_live_bridge.sh start >/dev/null 2>&1 &
        log_event "USB_LIVE_BRIDGE auto-started"
    fi
fi

# Optional OnionOS-style Boot-to-Last-Game (opt-in: auto_relaunch=1 in prefs.cfg)
if grep -q '^auto_relaunch=1' /mnt/sdcard/frogui/curator/prefs.cfg 2>/dev/null && [ -s /mnt/sdcard/frogui/recent.txt ]; then
    TOP_REC=$(head -n 1 /mnt/sdcard/frogui/recent.txt 2>/dev/null)
    AR_CORE=$(printf '%s' "$TOP_REC" | cut -d'|' -f1)
    AR_ROM=$(printf '%s' "$TOP_REC" | cut -d'|' -f3)
    if [ -n "$AR_CORE" ] && [ -n "$AR_ROM" ] && [ -f "$AR_ROM" ]; then
        if [ "$AR_CORE" = standalone ] || [ -f "$AR_CORE" ]; then
            printf '%s\n%s\n' "$AR_CORE" "$AR_ROM" > "$LAUNCH"
            LAUNCH_PENDING=1
            log_event "AUTO_RESUME queued last game: core=$AR_CORE rom=$AR_ROM"
        fi
    fi
fi

while true; do
    ITER=$((ITER+1))

    if [ "$LAUNCH_PENDING" = 1 ] && [ -s "$LAUNCH" ]; then
        log_event "queued launch request at UI-loop start iter=$ITER: $(sed -n '1,3p' "$LAUNCH" | tr '\n' '|')"
    else
        if [ -s "$LAUNCH" ]; then
            log_event "stale launch request at UI-loop start iter=$ITER: $(sed -n '1,3p' "$LAUNCH" | tr '\n' '|')"
        fi
        rm -f "$LAUNCH"
        log_event "--- iter $ITER: frogui ---"
        if [ ! -f "$FROGUI_CORE" ]; then
            log_event "ERROR: missing FROGUI_CORE=$FROGUI_CORE"
            save_crash_bundle "ui_missing" "$FROGUI_CORE" 127 0
            sleep 2
            continue
        fi
        : > /tmp/treefrog_ui.log
        UI_T0=$(date +%s 2>/dev/null || echo 0)
        "$PICOARCH" "$FROGUI_CORE" "$FROGUI_CORE" >> /tmp/treefrog_ui.log 2>&1 &
        UI_PID=$!
        log_event "ui started pid=$UI_PID iter=$ITER"
        UI_LAUNCHED=0
        UI_TICKS=0
        while process_running "$UI_PID"; do
            if [ -s "$LAUNCH" ]; then
                UI_LAUNCHED=1
                log_event "frogui launch request detected ui_pid=$UI_PID; stopping UI immediately"
                kill -TERM "$UI_PID" 2>/dev/null
                sleep 0.1
                process_running "$UI_PID" && kill -KILL "$UI_PID" 2>/dev/null
                break
            fi
            UI_TICKS=$((UI_TICKS + 1))
            if [ "$UI_TICKS" = 20 ] && [ "$ITER" = 1 ]; then
                # Flush first 4s of picoarch startup output to SD so hangs are always diagnosable
                tail -c 32768 /tmp/treefrog_ui.log > /mnt/sdcard/cubegm/logs/last_ui_startup.log 2>/dev/null
                sync
            fi
            sleep 0.2
        done
        wait "$UI_PID"
        RC=$?
        UI_T1=$(date +%s 2>/dev/null || echo 0)
        UI_ELAPSED=$((UI_T1 - UI_T0))
        [ "$UI_ELAPSED" -lt 0 ] && UI_ELAPSED=0
        save_clock_atomic
        sync
        if [ "$RC" != 0 ] && [ "$UI_LAUNCHED" = 0 ]; then
            mkdir -p /mnt/sdcard/cubegm/logs
            cp /tmp/treefrog_ui.log /mnt/sdcard/cubegm/logs/last_picoarch_crash.log
            [ -f /tmp/j2me_memory.log ] && cp /tmp/j2me_memory.log /mnt/sdcard/cubegm/logs/j2me_memory.log
            save_crash_bundle "ui" "$FROGUI_CORE" "$RC" "$UI_ELAPSED"
            if [ "$UI_ELAPSED" -lt 5 ]; then
                UI_CRASH_STREAK=$((UI_CRASH_STREAK + 1))
            else
                UI_CRASH_STREAK=0
            fi
        else
            UI_CRASH_STREAK=0
        fi
        log_event "frogui exited pid=$UI_PID rc=$RC elapsed=${UI_ELAPSED}s launched=$UI_LAUNCHED streak=$UI_CRASH_STREAK"
        # Boot-loop USB Rescue: if UI crashes 3x in a row (<5s), start USB Live Bridge (never kills icube!)
        if [ "$UI_CRASH_STREAK" -ge 3 ] && [ -f /tmp/usb_live_bridge.sh ]; then
            log_event "USB_RESCUE live bridge triggered after $UI_CRASH_STREAK consecutive fast UI crashes"
            UI_CRASH_STREAK=0
            /bin/sh /tmp/usb_live_bridge.sh start >> /tmp/treefrog_ui.log 2>&1
            sleep 5
            run_usb_debug_hook
            continue
        fi
        if [ "$RC" = 138 ] && [ ! -f "$DRV_FLAG" ] && [ -f "$DRV_SAFE" ]; then
            SIGBUS_N=$((SIGBUS_N+1))
            if [ "$SIGBUS_N" -ge 2 ]; then
                touch "$DRV_FLAG"
                sed -i "s|^TF_DRIVER=.*|TF_DRIVER=$DRV_SAFE|" /tmp/tfdevice.env
                log_event "driver: 2x SIGBUS with full driver; switching to SAFE variant permanently"
                sync
            fi
        fi
    fi
    LAUNCH_PENDING=0

    if [ -f "$LAUNCH" ]; then
        LAUNCH_KIND=$(sed -n '1p' "$LAUNCH")
        log_event "launch file detected kind=$LAUNCH_KIND line1=$(sed -n '1p' "$LAUNCH") line2=$(sed -n '2p' "$LAUNCH") line3=$(sed -n '3p' "$LAUNCH")"
        if [ "$LAUNCH_KIND" = standalone ]; then
            BIN_PATH=$(sed -n '2p' "$LAUNCH")
            ARG_PATH=$(sed -n '3p' "$LAUNCH")
            rm -f "$LAUNCH"
            sleep 0.05
            log_event "--- iter $ITER: standalone [$BIN_PATH] arg=[$ARG_PATH] ---"
            if [ ! -e "$BIN_PATH" ]; then
                log_event "ERROR: standalone missing BIN_PATH=$BIN_PATH"
                save_crash_bundle "app_missing" "$BIN_PATH" 127 0
                sleep 0.2
                continue
            fi
            log_event "standalone stat: $(ls -l "$BIN_PATH" 2>/dev/null) free=$(free -m 2>/dev/null | awk '/Mem:/{print $4"MB"}')"
            : > /tmp/treefrog_ui.log
            APP_T0=$(date +%s 2>/dev/null || echo 0)
            if [ -n "$ARG_PATH" ]; then
                case "$BIN_PATH" in
                    *.sh) /bin/sh "$BIN_PATH" "$ARG_PATH" >> /tmp/treefrog_ui.log 2>&1 & STANDALONE_PID=$! ;;
                    *)    "$BIN_PATH" "$ARG_PATH" >> /tmp/treefrog_ui.log 2>&1 & STANDALONE_PID=$! ;;
                esac
            else
                case "$BIN_PATH" in
                    *.sh) /bin/sh "$BIN_PATH" >> /tmp/treefrog_ui.log 2>&1 & STANDALONE_PID=$! ;;
                    *)    "$BIN_PATH" >> /tmp/treefrog_ui.log 2>&1 & STANDALONE_PID=$! ;;
                esac
            fi
            APP_LAUNCHED=0
            while process_running "$STANDALONE_PID"; do
                if [ -s "$LAUNCH" ]; then
                    APP_LAUNCHED=1
                    log_event "standalone frontend requested next launch; stopping pid=$STANDALONE_PID"
                    kill -TERM "$STANDALONE_PID" 2>/dev/null
                    sleep 0.1
                    process_running "$STANDALONE_PID" && kill -KILL "$STANDALONE_PID" 2>/dev/null
                    break
                fi
                sleep 1
            done
            wait "$STANDALONE_PID"
            STANDALONE_RC=$?
            APP_T1=$(date +%s 2>/dev/null || echo 0)
            APP_ELAPSED=$((APP_T1 - APP_T0))
            [ "$APP_ELAPSED" -lt 0 ] && APP_ELAPSED=0
            if [ -s "$LAUNCH" ]; then
                LAUNCH_PENDING=1
                log_event "standalone frontend returned a FrogUI launch request"
            fi
            log_event "standalone child exited pid=$STANDALONE_PID rc=$STANDALONE_RC elapsed=${APP_ELAPSED}s bin=$BIN_PATH"
            # CRITICAL: Never respawn Curator OS after an explicit shutdown request!
            # If USB 5V is keeping the SoC alive after power-pin was dropped, halt cleanly instead of looping.
            case "$BIN_PATH" in
                *shutdown.sh|*curator_poweroff|*powergpio)
                    log_event "POWEROFF_GUARD halting loop after $BIN_PATH (rc=$STANDALONE_RC)"
                    save_clock_atomic
                    sync
                    sync
                    umount /mnt/sdcard 2>/dev/null
                    poweroff -f 2>/dev/null || halt -f 2>/dev/null
                    while true; do sleep 60; done
                    ;;
            esac
            cp /tmp/treefrog_ui.log /mnt/sdcard/cubegm/logs/last_standalone.log 2>/dev/null
            if [ "$APP_LAUNCHED" = 0 ] && { [ "$STANDALONE_RC" != 0 ] || [ "$APP_ELAPSED" -lt 3 ]; }; then
                save_crash_bundle "app" "$BIN_PATH" "$STANDALONE_RC" "$APP_ELAPSED"
            fi
            save_clock_atomic
            prune_24h_logs
            sync
            run_usb_debug_hook
            # Re-enable USB Live Bridge after standalone MTP exits if configured
            if [ -f /tmp/usb_live_bridge.sh ] && [ -f /mnt/sdcard/frogui/curator/usb_live_boot ]; then
                /bin/sh /tmp/usb_live_bridge.sh start >/dev/null 2>&1 &
            fi
            sleep 0.2
            continue
        fi

        CORE_PATH=$(sed -n '1p' "$LAUNCH")
        ROM_PATH=$(sed -n '2p' "$LAUNCH")
        rm -f "$LAUNCH"
        if [ -n "$CORE_PATH" ] && [ -n "$ROM_PATH" ]; then
            sleep 0.05
            # Normalize bare core filename just in case an external app omitted the directory
            case "$CORE_PATH" in
                /*) ;;
                *)  CORE_PATH="/mnt/sdcard/cubegm/cores/$CORE_PATH" ;;
            esac
            if [ ! -f "$CORE_PATH" ]; then
                log_event "ERROR: missing CORE_PATH=$CORE_PATH for rom=$ROM_PATH"
                save_crash_bundle "core_missing" "$CORE_PATH" 127 0
                sleep 0.2
                continue
            fi
            if [ ! -f "$ROM_PATH" ]; then
                log_event "ERROR: missing ROM_PATH=$ROM_PATH for core=$CORE_PATH"
                save_crash_bundle "rom_missing" "$ROM_PATH" 127 0
                sleep 0.2
                continue
            fi
            BIN="$PICOARCH"
            case "$CORE_PATH" in
                *gpsp*|*pcsx*|*ps1*|*ppsspp*) [ -f "$PICOARCH_HI" ] && BIN="$PICOARCH_HI" ;;
            esac
            log_event "GAME_START iter=$ITER core=$CORE_PATH rom=$ROM_PATH frontend=$BIN free=$(free -m 2>/dev/null | awk '/Mem:/{print $4"MB"}')"
            : > /tmp/treefrog_ui.log
            # Start lightweight in-game hotkey helper (Hold SELECT / 2x SELECT / L2+R2 -> Menu; R2 -> 1-button RPG Turbo!)
            HOTKEY_PID=""
            if [ -x /mnt/sdcard/cubegm/curator_hotkeyd ]; then
                HK_MODE=$(sed -n 's/^emu_menu_hotkey=//p' /mnt/sdcard/frogui/curator/prefs.cfg 2>/dev/null | head -n 1)
                HK_R2=$(sed -n 's/^emu_r2_turbo=//p' /mnt/sdcard/frogui/curator/prefs.cfg 2>/dev/null | head -n 1)
                case "$HK_MODE" in ''|*[!0-9]*) HK_MODE=0 ;; esac
                case "$HK_R2"   in ''|*[!0-9]*) HK_R2=1 ;; esac
                # Disable single-button R2 turbo on PS1/Arcade where R2 can be a real game button
                case "$CORE_PATH" in *pcsx*|*qpsx*|*ps1*|*fbalpha*|*fbneo*|*mame*) HK_R2=0 ;; esac
                if [ "$HK_MODE" != 3 ] || [ "$HK_R2" = 1 ]; then
                    cp /mnt/sdcard/cubegm/curator_hotkeyd /tmp/curator_hotkeyd 2>/dev/null
                    chmod 755 /tmp/curator_hotkeyd 2>/dev/null
                    /tmp/curator_hotkeyd --menu-mode="$HK_MODE" --r2-turbo="$HK_R2" >/dev/null 2>&1 &
                    HOTKEY_PID=$!
                    log_event "HOTKEYD started pid=$HOTKEY_PID mode=$HK_MODE r2_turbo=$HK_R2"
                fi
            fi
            GAME_T0=$(date +%s 2>/dev/null || echo 0)
            "$BIN" "$CORE_PATH" "$ROM_PATH" >> /tmp/treefrog_ui.log 2>&1 &
            GAME_PID=$!
            log_event "game pid=$GAME_PID exe=$(readlink "/proc/$GAME_PID/exe" 2>/dev/null)"
            GAME_LAUNCHED=0
            while process_running "$GAME_PID"; do
                if [ -s "$LAUNCH" ]; then
                    GAME_LAUNCHED=1
                    log_event "game frontend requested next launch; stopping pid=$GAME_PID"
                    kill -TERM "$GAME_PID" 2>/dev/null
                    sleep 0.1
                    process_running "$GAME_PID" && kill -KILL "$GAME_PID" 2>/dev/null
                    break
                fi
                sleep 1
            done
            wait "$GAME_PID"
            GRC=$?
            if [ -n "$HOTKEY_PID" ]; then
                kill -TERM "$HOTKEY_PID" 2>/dev/null
                wait "$HOTKEY_PID" 2>/dev/null
            fi
            GAME_T1=$(date +%s 2>/dev/null || echo 0)
            GAME_ELAPSED=$((GAME_T1 - GAME_T0))
            [ "$GAME_ELAPSED" -lt 0 ] && GAME_ELAPSED=0
            save_clock_atomic
            if [ -s "$LAUNCH" ]; then
                LAUNCH_PENDING=1
                log_event "game frontend returned a FrogUI launch request"
            fi
            log_event "GAME_EXIT pid=$GAME_PID rc=$GRC elapsed=${GAME_ELAPSED}s core=$(basename "$CORE_PATH") rom=$(basename "$ROM_PATH") free=$(free -m 2>/dev/null | awk '/Mem:/{print $4"MB"}')"
            record_playtime "$ROM_PATH" "$GAME_ELAPSED"
            mkdir -p /mnt/sdcard/cubegm/logs
            tail -c 65536 /tmp/treefrog_ui.log > /mnt/sdcard/cubegm/logs/last_game.log 2>/dev/null
            if [ "$GAME_LAUNCHED" = 0 ] && { [ "$GRC" != 0 ] || [ "$GAME_ELAPSED" -lt 5 ]; }; then
                save_crash_bundle "game" "$ROM_PATH" "$GRC" "$GAME_ELAPSED"
            fi
            prune_24h_logs
            sync
        fi
    fi
    sleep 0.05
done
