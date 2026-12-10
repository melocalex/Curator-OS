/*
 * Curator OS v5.0 — 24-Hour Rotating Hardware, App & Gameplay Logger
 *
 * Writes structured diagnostic logs to <SD>/frogui/curator/logs/curator_YYYYMMDD_HH.log.
 * - Zero persistent open file descriptors (USB-mode & FAT32 safe: open -> write -> close).
 * - Automatic 24-hour retention (86400s mtime prune + max 24 files / 256 KiB per file cap).
 * - Never called inside render_*(); records boot, storage, CDB3 status, RAM snapshots,
 *   game/app launch validation (checking core + ROM existence), and clean shutdown.
 */
#ifndef CURATOR_LOG_H
#define CURATOR_LOG_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#define CLOG_RETENTION_SECS  86400
#define CLOG_MAX_FILE_BYTES  (256 * 1024)
#define CLOG_MAX_FILES       24

static char   g_clog_dir[320] = {0};
static int    g_clog_ready = 0;
static time_t g_clog_last_prune = 0;
static int    g_clog_active_files = 0;
static uint32_t g_clog_total_bytes = 0;

static void clog_mkdir_p(const char *path) {
    char tmp[320];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len > 1 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

typedef struct {
    char   name[128];
    time_t mtime;
    uint32_t size;
} CLogEntry;

/* Sort newest FIRST by filename order (immune to Mac vs device fake-RTC mtime jumps!) */
static int clog_cmp_name_desc(const void *a, const void *b) {
    const CLogEntry *ea = (const CLogEntry *)a;
    const CLogEntry *eb = (const CLogEntry *)b;
    return strcmp(eb->name, ea->name);
}

static void clog_prune_24h(void) {
    if (!g_clog_ready || !g_clog_dir[0]) return;
    time_t now = time(NULL);
    g_clog_last_prune = now;
    int valid_clock = (now >= 1577836800); /* >= 2020-01-01 */

    DIR *d = opendir(g_clog_dir);
    if (!d) return;

    CLogEntry ents[96];
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < 96) {
        const char *nm = de->d_name;
        if (nm[0] == '.') continue;
        size_t l = strlen(nm);
        if (l < 4 || strcmp(nm + l - 4, ".log") != 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", g_clog_dir, nm);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        /* Delete strictly older than 24h when clock is valid */
        if (valid_clock && st.st_mtime > 0 && now > st.st_mtime &&
            (now - st.st_mtime) > CLOG_RETENTION_SECS) {
            unlink(full);
            continue;
        }
        snprintf(ents[n].name, sizeof(ents[n].name), "%s", nm);
        ents[n].mtime = st.st_mtime;
        ents[n].size  = (uint32_t)st.st_size;
        n++;
    }
    closedir(d);

    if (n > 1) qsort(ents, (size_t)n, sizeof(CLogEntry), clog_cmp_name_desc);

    /* Enforce bounded count (<= 24 hourly files) even if RTC clock is frozen */
    int kept = 0;
    uint32_t tot_bytes = 0;
    for (int i = 0; i < n; i++) {
        if (i >= CLOG_MAX_FILES) {
            char full[512];
            snprintf(full, sizeof(full), "%s/%s", g_clog_dir, ents[i].name);
            unlink(full);
        } else {
            kept++;
            tot_bytes += ents[i].size;
        }
    }
    g_clog_active_files = kept;
    g_clog_total_bytes  = tot_bytes;
}

static void clog_init(const char *sd_root) {
    if (!sd_root || !sd_root[0]) return;
    snprintf(g_clog_dir, sizeof(g_clog_dir), "%s/frogui/curator/logs", sd_root);
    clog_mkdir_p(g_clog_dir);
    struct stat st;
    g_clog_ready = (stat(g_clog_dir, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
    if (g_clog_ready) clog_prune_24h();
}

static void clog_write(const char *level, const char *fmt, ...) {
    if (!g_clog_ready || !g_clog_dir[0]) return;
    time_t now = time(NULL);
    if (now - g_clog_last_prune >= 600) clog_prune_24h();

    struct tm tmv;
    struct tm *tm_p = localtime_r(&now, &tmv);
    char fname[512];
    char ts[32];
    if (tm_p && now >= 1577836800) {
        snprintf(fname, sizeof(fname), "%s/curator_%04d%02d%02d_%02d.log",
                 g_clog_dir, tm_p->tm_year + 1900, tm_p->tm_mon + 1, tm_p->tm_mday, tm_p->tm_hour);
        snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d",
                 tm_p->tm_year + 1900, tm_p->tm_mon + 1, tm_p->tm_mday,
                 tm_p->tm_hour, tm_p->tm_min, tm_p->tm_sec);
    } else {
        snprintf(fname, sizeof(fname), "%s/curator_nortc.log", g_clog_dir);
        snprintf(ts, sizeof(ts), "UP+%ld", (long)now);
    }

    /* Rotate file at 256 KiB instead of silently dropping records (works even in nortc mode!) */
    struct stat st;
    if (stat(fname, &st) == 0 && st.st_size >= CLOG_MAX_FILE_BYTES) {
        char prev[528];
        snprintf(prev, sizeof(prev), "%s.prev", fname);
        rename(fname, prev);
    }

    FILE *f = fopen(fname, "a");
    if (!f) return;

    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    /* Strip newlines to keep 1 structured record per line */
    for (char *p = msg; *p; p++) {
        if (*p == '\n' || *p == '\r') *p = ' ';
    }

    int n_written = fprintf(f, "%s [%-4s] %s\n", ts, level ? level : "INFO", msg);
    fclose(f);
    if (n_written > 0) {
        if (g_clog_active_files < 1) g_clog_active_files = 1;
        g_clog_total_bytes += (uint32_t)n_written;
    }
}

static void clog_get_stats(int *out_files, uint32_t *out_bytes) {
    if (out_files) *out_files = g_clog_active_files;
    if (out_bytes) *out_bytes = g_clog_total_bytes;
}

#endif /* CURATOR_LOG_H */
