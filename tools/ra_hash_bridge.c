/*
 * tools/ra_hash_bridge.c — Thin C bridge exposing official RetroAchievements rcheevos rc_hash
 * (MIT-licensed upstream third_party/rcheevos) for exact console-specific ROM hashing.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "rc_hash.h"

int curator_ra_hash_buffer(uint32_t console_id, const uint8_t *buffer, size_t size, char out_hash[33]) {
    if (!out_hash) return 0;
    out_hash[0] = '\0';
    if (!buffer || size == 0) return 0;
    return rc_hash_generate_from_buffer(out_hash, console_id, buffer, size);
}

int curator_ra_hash_file(uint32_t console_id, const char *path, char out_hash[33]) {
    if (!out_hash) return 0;
    out_hash[0] = '\0';
    if (!path || !path[0]) return 0;
    return rc_hash_generate_from_file(out_hash, console_id, path);
}
