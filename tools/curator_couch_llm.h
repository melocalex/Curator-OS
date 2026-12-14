/*
 * tools/curator_couch_llm.h — Portable C99 On-Device PLE TinyLM Inference Runtime
 *                             for Curator OS "Amigo de Sofa" (Couch Friend)
 *
 * Wraps MIT-licensed slvDev/esp32-ai/runtime/llm.h ("PLE\0" 4-bit group-wise quantized
 * Gemma-style Per-Layer Embeddings transformer) + CTK1 compact BPE tokenizer.
 *
 * Runs identically on:
 *   - R36HD MIPS32r2 Linux 4.4 (mmap'd from /mnt/sdcard/frogui/curator/curator_couch_llm.bin)
 *   - macOS arm64 Studio host  (mmap'd from build/curator_couch_llm.bin)
 *
 * Memory footprint: ~1.3 MB mmap'd file + ~1.4 MB scratch (0 bytes when disabled/unloaded).
 */
#ifndef CURATOR_COUCH_LLM_H
#define CURATOR_COUCH_LLM_H

#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "esp32_ai_llm.h"

#define CTK1_MAX_VOCAB 8192
#define CTK1_MAX_TOK_LEN 64

typedef struct {
    int       loaded;
    int       fd;
    void     *mmap_ptr;
    size_t    mmap_size;
    Model     model;
    Scratch   scratch;
    void     *scratch_blob;

    /* CTK1 compact tokenizer */
    uint32_t  vocab_size;
    uint32_t  bos_id;
    uint32_t  eos_id;
    uint32_t  out_id;
    uint32_t  tok_pair_stamp;
    char     *tok_str[CTK1_MAX_VOCAB];
    uint8_t   tok_len[CTK1_MAX_VOCAB];
    char     *tok_arena;

    /* Optional FBL1 zero-RAM mmap'd Claude Fable 5.2 curated reaction pack */
    int       fbl_fd;
    void     *fbl_ptr;
    size_t    fbl_size;
    uint32_t  fbl_count;
    uint32_t  fbl_str_size;
} CouchLLM;

static void couch_llm_free(CouchLLM *ctx) {
    if (!ctx) return;
    if (ctx->scratch_blob) { free(ctx->scratch_blob); ctx->scratch_blob = NULL; }
    if (ctx->tok_arena) { free(ctx->tok_arena); ctx->tok_arena = NULL; }
    if (ctx->fbl_ptr && ctx->fbl_ptr != MAP_FAILED) {
        munmap(ctx->fbl_ptr, ctx->fbl_size);
        ctx->fbl_ptr = NULL;
    }
    if (ctx->fbl_fd >= 0) { close(ctx->fbl_fd); ctx->fbl_fd = -1; }
    if (ctx->mmap_ptr && ctx->mmap_ptr != MAP_FAILED) {
        munmap(ctx->mmap_ptr, ctx->mmap_size);
        ctx->mmap_ptr = NULL;
    }
    if (ctx->fd >= 0) { close(ctx->fd); ctx->fd = -1; }
    memset(ctx, 0, sizeof(*ctx));
    ctx->fd = -1;
    ctx->fbl_fd = -1;
}

static int couch_llm_load_tokenizer(CouchLLM *ctx, const char *tok_path) {
    FILE *f = fopen(tok_path, "rb");
    if (!f) return -1;
    uint8_t hdr[20];
    if (fread(hdr, 1, 20, f) != 20 || memcmp(hdr, "CTK1", 4) != 0) {
        fclose(f);
        return -1;
    }
    uint32_t vs = 0, bos = 0, eos = 0, out = 0;
    memcpy(&vs,  hdr + 4,  4);
    memcpy(&bos, hdr + 8,  4);
    memcpy(&eos, hdr + 12, 4);
    memcpy(&out, hdr + 16, 4);
    if (vs == 0 || vs > CTK1_MAX_VOCAB) { fclose(f); return -1; }

    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 20, SEEK_SET);
    if (fsz <= 20 || fsz > 1024 * 1024) { fclose(f); return -1; }

    size_t body_sz = (size_t)(fsz - 20);
    uint8_t *raw = (uint8_t *)malloc(body_sz);
    if (!raw) { fclose(f); return -1; }
    if (fread(raw, 1, body_sz, f) != body_sz) { free(raw); fclose(f); return -1; }
    fclose(f);

    ctx->tok_arena = (char *)malloc(body_sz + vs + 16);
    if (!ctx->tok_arena) { free(raw); return -1; }

    size_t rp = 0, ap = 0;
    for (uint32_t i = 0; i < vs; i++) {
        if (rp >= body_sz) { free(raw); return -1; }
        uint8_t l = raw[rp++];
        if (rp + l > body_sz) { free(raw); return -1; }
        ctx->tok_str[i] = ctx->tok_arena + ap;
        ctx->tok_len[i] = l;
        memcpy(ctx->tok_arena + ap, raw + rp, l);
        ctx->tok_arena[ap + l] = '\0';
        ap += (size_t)l + 1;
        rp += l;
    }
    ctx->tok_pair_stamp = 0;
    if (body_sz - rp >= 8 && memcmp(raw + rp, "CPST", 4) == 0) {
        memcpy(&ctx->tok_pair_stamp, raw + rp + 4, 4);
    }
    free(raw);

    ctx->vocab_size = vs;
    ctx->bos_id = bos;
    ctx->eos_id = eos;
    ctx->out_id = out;
    return 0;
}

static void couch_fbl_try_load(CouchLLM *ctx, const char *model_path) {
    if (!ctx || !model_path) return;
    char fpath[512];
    const char *slash = strrchr(model_path, '/');
    if (slash) {
        size_t dlen = (size_t)(slash - model_path);
        if (dlen + 26 >= sizeof(fpath)) return;
        memcpy(fpath, model_path, dlen);
        memcpy(fpath + dlen, "/curator_fable_pack.bin", 24);
    } else {
        snprintf(fpath, sizeof(fpath), "curator_fable_pack.bin");
    }
    int fd = open(fpath, O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 16) { close(fd); return; }
    void *mp = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mp == MAP_FAILED) { close(fd); return; }
    const uint8_t *b = (const uint8_t *)mp;
    uint32_t ver = 0, cnt = 0, ssz = 0;
    memcpy(&ver, b + 4, 4);
    memcpy(&cnt, b + 8, 4);
    memcpy(&ssz, b + 12, 4);
    size_t need = 16u + (size_t)cnt * 12u + (size_t)ssz;
    if (memcmp(b, "FBL1", 4) != 0 || ver != 1 || cnt == 0 || need > (size_t)st.st_size) {
        munmap(mp, (size_t)st.st_size);
        close(fd);
        return;
    }
    ctx->fbl_fd = fd;
    ctx->fbl_ptr = mp;
    ctx->fbl_size = (size_t)st.st_size;
    ctx->fbl_count = cnt;
    ctx->fbl_str_size = ssz;
}

static uint64_t couch_fnv1a64(const char *s) {
    uint64_t h = 0xCBF29CE484222325ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)(*p);
        h *= 0x100000001B3ULL;
    }
    return h;
}

static size_t couch_fbl_norm(const char *src, size_t len, char *dst, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; i < len && j + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) dst[j++] = (char)c;
    }
    dst[j] = '\0';
    return j;
}

static int couch_fbl_find_hash(const CouchLLM *ctx, uint64_t h, uint32_t seed, char *out_buf, size_t out_cap) {
    if (!ctx || !ctx->fbl_ptr || ctx->fbl_count == 0) return 0;
    const uint8_t *base = (const uint8_t *)ctx->fbl_ptr;
    const uint8_t *idx_base = base + 16;
    const char *str_base = (const char *)(base + 16 + (size_t)ctx->fbl_count * 12u);

    uint32_t lo = 0, hi = ctx->fbl_count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        uint64_t kh = 0;
        memcpy(&kh, idx_base + (size_t)mid * 12u, 8);
        if (kh < h) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= ctx->fbl_count) return 0;
    uint64_t kh0 = 0;
    memcpy(&kh0, idx_base + (size_t)lo * 12u, 8);
    if (kh0 != h) return 0;

    uint32_t end = lo + 1;
    while (end < ctx->fbl_count) {
        uint64_t khe = 0;
        memcpy(&khe, idx_base + (size_t)end * 12u, 8);
        if (khe != h) break;
        end++;
    }
    uint32_t pick = lo + (seed % (end - lo));
    uint32_t off = 0;
    memcpy(&off, idx_base + (size_t)pick * 12u + 8u, 4);
    if (off >= ctx->fbl_str_size) return 0;
    const char *s = str_base + off;
    size_t max_rem = ctx->fbl_str_size - off;
    size_t slen = 0;
    while (slen < max_rem && s[slen] != '\0' && slen + 1 < out_cap) {
        out_buf[slen] = s[slen];
        slen++;
    }
    out_buf[slen] = '\0';
    return (int)slen;
}

static int couch_fbl_lookup_prompt(const CouchLLM *ctx, const char *clean_prompt, uint32_t seed, char *out_buf, size_t out_cap) {
    if (!ctx || !ctx->fbl_ptr || !clean_prompt) return 0;
    const char *p = clean_prompt;
    const char *lang = "EN";
    if (strncmp(p, "<PT>", 4) == 0) { lang = "PT"; p += 4; }
    else if (strncmp(p, "<EN>", 4) == 0) { lang = "EN"; p += 4; }
    while (*p == ' ') p++;

    const char *out_pos = strstr(p, "<OUT>");
    size_t plen = out_pos ? (size_t)(out_pos - p) : strlen(p);
    while (plen > 0 && p[plen - 1] == ' ') plen--;

    /* Split by '|' into segments: seg[0]=game, locate <TAG>, next seg=detail */
    const char *g_start = p;
    const char *bar1 = (const char *)memchr(p, '|', plen);
    if (!bar1) return 0;
    size_t g_len = (size_t)(bar1 - g_start);
    while (g_len > 0 && g_start[g_len - 1] == ' ') g_len--;

    const char *tag_s = NULL;
    size_t tag_len = 0;
    const char *det_s = NULL;
    size_t det_len = 0;

    const char *cur = bar1 + 1;
    const char *endp = p + plen;
    while (cur < endp) {
        while (cur < endp && *cur == ' ') cur++;
        const char *nb = (const char *)memchr(cur, '|', (size_t)(endp - cur));
        const char *se = nb ? nb : endp;
        while (se > cur && se[-1] == ' ') se--;
        size_t sl = (size_t)(se - cur);
        if (sl >= 3 && cur[0] == '<' && cur[sl - 1] == '>') {
            tag_s = cur + 1;
            tag_len = sl - 2;
            if (nb && nb + 1 < endp) {
                det_s = nb + 1;
                while (det_s < endp && *det_s == ' ') det_s++;
                const char *de = endp;
                while (de > det_s && de[-1] == ' ') de--;
                det_len = (size_t)(de - det_s);
            }
            break;
        }
        cur = nb ? (nb + 1) : endp;
    }
    if (!tag_s || tag_len == 0 || tag_len > 12) return 0;

    char tag_up[16];
    for (size_t i = 0; i < tag_len; i++) tag_up[i] = (char)toupper((unsigned char)tag_s[i]);
    tag_up[tag_len] = '\0';

    char ng[128], nd[128];
    if (couch_fbl_norm(g_start, g_len, ng, sizeof(ng)) == 0) return 0;
    size_t nd_len = det_s ? couch_fbl_norm(det_s, det_len, nd, sizeof(nd)) : 0;

    char key[320];
    if (nd_len > 0) {
        snprintf(key, sizeof(key), "%s|%s|%s|%s", lang, tag_up, ng, nd);
        int hit = couch_fbl_find_hash(ctx, couch_fnv1a64(key), seed, out_buf, out_cap);
        if (hit > 0) return hit;
    }
    if (strcmp(tag_up, "START") == 0 || strcmp(tag_up, "LIFE") == 0 ||
        strcmp(tag_up, "QUIET") == 0 || strcmp(tag_up, "NEXT") == 0 ||
        strcmp(tag_up, "ACH") == 0 || strcmp(tag_up, "BOSS") == 0 ||
        strcmp(tag_up, "STAGE") == 0) {
        snprintf(key, sizeof(key), "%s|%s|%s", lang, tag_up, ng);
        int hit = couch_fbl_find_hash(ctx, couch_fnv1a64(key), seed, out_buf, out_cap);
        if (hit > 0) return hit;
    }
    return 0;
}

static int couch_llm_init(CouchLLM *ctx, const char *model_path, const char *tok_path) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->fd = -1;
    ctx->fbl_fd = -1;
    if (!model_path || !tok_path) return -1;

    if (couch_llm_load_tokenizer(ctx, tok_path) != 0) {
        couch_llm_free(ctx);
        return -1;
    }

    int fd = open(model_path, O_RDONLY);
    if (fd < 0) { couch_llm_free(ctx); return -1; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)LLM_HEADER_BYTES) {
        close(fd);
        couch_llm_free(ctx);
        return -1;
    }
    void *mp = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (mp == MAP_FAILED) {
        close(fd);
        couch_llm_free(ctx);
        return -1;
    }
    ctx->fd = fd;
    ctx->mmap_ptr = mp;
    ctx->mmap_size = (size_t)st.st_size;

    if (llm_load((const uint8_t *)mp, &ctx->model) != 0) {
        couch_llm_free(ctx);
        return -1;
    }
    uint32_t model_pair_stamp = 0;
    if (ctx->mmap_size >= 8 && memcmp((const uint8_t *)mp + ctx->mmap_size - 8, "CPST", 4) == 0) {
        memcpy(&model_pair_stamp, (const uint8_t *)mp + ctx->mmap_size - 4, 4);
    }
    if ((model_pair_stamp != 0 || ctx->tok_pair_stamp != 0) && model_pair_stamp != ctx->tok_pair_stamp) {
        couch_llm_free(ctx);
        return -1;
    }
    if (ctx->model.out_vocab > (int)ctx->vocab_size) {
        couch_llm_free(ctx);
        return -1;
    }

    /* Single contiguous float scratch allocation matching llm.h Scratch layout */
    Cfg *c = &ctx->model.c;
    size_t D = (size_t)c->dim;
    size_t L = (size_t)c->n_layers;
    size_t P = (size_t)c->ple_dim;
    size_t F = (size_t)c->ffn;
    size_t S = (size_t)c->seq_len;
    size_t V = (size_t)ctx->model.out_vocab;

    size_t n_floats = D + D + 3 * D + D + F + F + L * P + L * P + L * P + V + S + (2 * L * S * D) + 64;
    float *blob = (float *)calloc(n_floats, sizeof(float));
    if (!blob) { couch_llm_free(ctx); return -1; }
    ctx->scratch_blob = blob;

    float *p = blob;
    ctx->scratch.x      = p; p += D;
    ctx->scratch.h      = p; p += D;
    ctx->scratch.qkv    = p; p += 3 * D;
    ctx->scratch.att    = p; p += D;
    ctx->scratch.g1     = p; p += F;
    ctx->scratch.g2     = p; p += F;
    ctx->scratch.ple    = p; p += L * P;
    ctx->scratch.tmpP   = p; p += L * P;
    ctx->scratch.trow   = p; p += (L * P > D ? L * P : D);
    ctx->scratch.logits = p; p += V;
    ctx->scratch.scores = p; p += S;
    ctx->scratch.kcache = p; p += L * S * D;
    ctx->scratch.vcache = p; p += L * S * D;

    ctx->loaded = 1;
    couch_fbl_try_load(ctx, model_path);
    return 0;
}

/* Zero-CPU in-game initializer: mmaps ONLY curator_fable_pack.bin (0 weights, 0 float scratch RAM!).
 * Prevents L1/L2 cache thrashing on single-core 589 BogoMIPS MIPS 74Kc during live 60 FPS gameplay! */
static inline int couch_fbl_init_only(CouchLLM *ctx, const char *model_path) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->fd = -1;
    ctx->fbl_fd = -1;
    if (!model_path) return -1;
    couch_fbl_try_load(ctx, model_path);
    return (ctx->fbl_ptr && ctx->fbl_count > 0) ? 0 : -1;
}

/* Clean UTF-8 Latin text to pure printable ASCII matching training corpus */
static void couch_ascii_clean(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (p && *p && j + 1 < cap) {
        unsigned char c = *p++;
        if (c < 0x80) {
            if (c >= 0x20 && c <= 0x7E) dst[j++] = (char)c;
            else dst[j++] = ' ';
        } else if (c == 0xC3 && *p) {
            unsigned char n = *p++;
            char rep = ' ';
            if (n >= 0x80 && n <= 0x85) rep = 'A';
            else if (n == 0x87) rep = 'C';
            else if (n >= 0x88 && n <= 0x8B) rep = 'E';
            else if (n >= 0x8C && n <= 0x8F) rep = 'I';
            else if (n >= 0x92 && n <= 0x96) rep = 'O';
            else if (n >= 0x99 && n <= 0x9C) rep = 'U';
            else if (n >= 0xA0 && n <= 0xA5) rep = 'a';
            else if (n == 0xA7) rep = 'c';
            else if (n >= 0xA8 && n <= 0xAB) rep = 'e';
            else if (n >= 0xAC && n <= 0xAF) rep = 'i';
            else if (n >= 0xB2 && n <= 0xB6) rep = 'o';
            else if (n >= 0xB9 && n <= 0xBC) rep = 'u';
            if (rep != ' ') dst[j++] = rep;
        } else if (c == 0xC2 && *p) {
            p++;
            dst[j++] = ' ';
        } else if (c == 0xE2 && p[0] && p[1]) {
            p += 2;
            dst[j++] = '-';
        }
    }
    dst[j] = '\0';
}

static inline int couch_fbl_lookup_only(const CouchLLM *ctx, const char *prompt,
                                        char *out_buf, size_t out_cap, uint32_t seed) {
    if (!ctx || !ctx->fbl_ptr || !prompt || !out_buf || out_cap < 16) return 0;
    out_buf[0] = '\0';
    char clean_prompt[320];
    couch_ascii_clean(prompt, clean_prompt, sizeof(clean_prompt));
    return couch_fbl_lookup_prompt(ctx, clean_prompt, seed, out_buf, out_cap);
}

/* Greedy longest-match tokenizer over CTK1 vocabulary, strictly preserving <SPECIAL> tokens! */
static int couch_encode(const CouchLLM *ctx, const char *text, int *out_ids, int max_ids) {
    int n = 0;
    if (n < max_ids) out_ids[n++] = (int)ctx->bos_id;
    size_t len = strlen(text);
    size_t pos = 0;

    /* Cache single-space token ID once */
    int space_id = -1;
    for (uint32_t i = 0; i < ctx->vocab_size; i++) {
        if (ctx->tok_len[i] == 1 && ctx->tok_str[i][0] == ' ') { space_id = (int)i; break; }
    }

    while (pos < len && n < max_ids) {
        /* 1. If we are right at a special control token like <PT>, <START>, <OUT>, match it immediately! */
        if (text[pos] == '<') {
            int sp_id = -1;
            size_t sp_l = 0;
            for (uint32_t i = 0; i < ctx->vocab_size && i < 32; i++) {
                uint8_t tl = ctx->tok_len[i];
                if (tl >= 3 && ctx->tok_str[i][0] == '<' && ctx->tok_str[i][tl - 1] == '>' &&
                    pos + tl <= len && memcmp(text + pos, ctx->tok_str[i], tl) == 0) {
                    if (tl > sp_l) { sp_l = tl; sp_id = (int)i; }
                }
            }
            if (sp_id >= 0) {
                out_ids[n++] = sp_id;
                pos += sp_l;
                continue;
            }
        }
        /* 2. Never let a " <" BPE merge swallow the '<' of a special token right after a space! */
        if (text[pos] == ' ' && pos + 1 < len && text[pos + 1] == '<' && space_id >= 0) {
            int next_is_special = 0;
            for (uint32_t i = 0; i < ctx->vocab_size && i < 32; i++) {
                uint8_t tl = ctx->tok_len[i];
                if (tl >= 3 && ctx->tok_str[i][0] == '<' && ctx->tok_str[i][tl - 1] == '>' &&
                    pos + 1 + tl <= len && memcmp(text + pos + 1, ctx->tok_str[i], tl) == 0) {
                    next_is_special = 1;
                    break;
                }
            }
            if (next_is_special) {
                out_ids[n++] = space_id;
                pos++;
                continue;
            }
        }

        int best_id = -1;
        size_t best_l = 0;
        for (uint32_t i = 0; i < ctx->vocab_size; i++) {
            uint8_t tl = ctx->tok_len[i];
            if (tl == 0 || tl <= best_l || pos + tl > len) continue;
            if (memcmp(text + pos, ctx->tok_str[i], tl) == 0) {
                best_l = tl;
                best_id = (int)i;
            }
        }
        if (best_id >= 0) {
            out_ids[n++] = best_id;
            pos += best_l;
        } else {
            pos++; /* skip unmapped byte safely */
        }
    }
    return n;
}

/* Simple xorshift32 PRNG for lightweight top-k temperature sampling */
static uint32_t couch_rng_u32(uint32_t *st) {
    uint32_t x = *st ? *st : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *st = x;
    return x;
}

static int couch_sample_token(const float *logits, int vocab, float temp, int top_k, uint32_t *rng) {
    if (temp <= 0.05f || top_k <= 1) {
        int best = 0;
        float bv = logits[0];
        for (int i = 1; i < vocab; i++) {
            if (logits[i] > bv) { bv = logits[i]; best = i; }
        }
        return best;
    }
    if (top_k > 16) top_k = 16;
    int ids[16];
    float vals[16];
    for (int k = 0; k < top_k; k++) { ids[k] = 0; vals[k] = -1e30f; }

    for (int i = 0; i < vocab; i++) {
        float v = logits[i];
        if (v > vals[top_k - 1]) {
            int pos = top_k - 1;
            while (pos > 0 && v > vals[pos - 1]) {
                vals[pos] = vals[pos - 1];
                ids[pos] = ids[pos - 1];
                pos--;
            }
            vals[pos] = v;
            ids[pos] = i;
        }
    }
    float mx = vals[0];
    float probs[16], sum = 0.0f;
    for (int k = 0; k < top_k; k++) {
        probs[k] = expf((vals[k] - mx) / temp);
        sum += probs[k];
    }
    float r = ((float)(couch_rng_u32(rng) & 0xFFFFu) / 65536.0f) * sum;
    float acc = 0.0f;
    for (int k = 0; k < top_k; k++) {
        acc += probs[k];
        if (r <= acc) return ids[k];
    }
    return ids[0];
}

/*
 * Generate a Couch Friend response from a structured prompt (ending in "<OUT>").
 * Writes clean trimmed ASCII into out_buf[out_cap]. Returns generated char length (>0) or 0.
 */
static int couch_llm_generate(CouchLLM *ctx, const char *raw_prompt,
                              char *out_buf, size_t out_cap,
                              int max_new_tokens, float temp, uint32_t seed) {
    if (!ctx || !ctx->loaded || !raw_prompt || !out_buf || out_cap < 8) return 0;
    out_buf[0] = '\0';

    char clean_prompt[320];
    couch_ascii_clean(raw_prompt, clean_prompt, sizeof(clean_prompt));

    /* Tier 1: Zero-RAM <0.05ms lookup in curated Claude Fable 5.2 pack (if present) */
    uint32_t rng = seed ? seed : (uint32_t)time(NULL);
    if (ctx->fbl_ptr) {
        int fhit = couch_fbl_lookup_prompt(ctx, clean_prompt, rng, out_buf, out_cap);
        if (fhit > 0) return fhit;
    }

    int ids[160];
    int max_ctx = ctx->model.c.seq_len;
    if (max_ctx > 160) max_ctx = 160;
    int plen = couch_encode(ctx, clean_prompt, ids, max_ctx - 24);
    if (plen <= 0) return 0;

    /* Prefill prompt tokens */
    int pos = 0;
    for (int i = 0; i < plen && pos < max_ctx - 1; i++, pos++) {
        llm_forward(&ctx->model, ids[i], pos, &ctx->scratch);
    }

    size_t out_len = 0;
    for (int step = 0; step < max_new_tokens && pos < max_ctx - 1; step++) {
        /* Two-stage sampling: high diversity on opening token, crisp factual copying afterwards */
        int tk = (step == 0) ? 12 : 4;
        float st = (step == 0)
            ? ((temp > 0.10f && temp < 0.75f) ? 0.75f : temp)
            : ((temp > 0.25f) ? 0.22f : temp);
        int nxt = couch_sample_token(ctx->scratch.logits, ctx->model.out_vocab, st, tk, &rng);
        if (nxt == (int)ctx->eos_id || nxt == (int)ctx->bos_id || nxt == 0) break;
        const char *piece = (nxt >= 0 && (uint32_t)nxt < ctx->vocab_size) ? ctx->tok_str[nxt] : "";
        /* Stop if model emits a control token like <PT>, <EN>, <OUT> */
        if (piece[0] == '<' && strchr(piece, '>')) break;
        size_t pl = strlen(piece);
        for (size_t k = 0; k < pl && out_len + 1 < out_cap; k++) {
            char ch = piece[k];
            if (out_len == 0 && ch == ' ') continue; /* strip leading space */
            if (ch == '\n' || ch == '\r') ch = ' ';
            out_buf[out_len++] = ch;
        }
        out_buf[out_len] = '\0';
        if (out_len + 2 >= out_cap) break;
        llm_forward(&ctx->model, nxt, pos++, &ctx->scratch);
    }

    /* Trim trailing whitespace */
    while (out_len > 0 && (out_buf[out_len - 1] == ' ' || out_buf[out_len - 1] == '\t'))
        out_buf[--out_len] = '\0';
    return (int)out_len;
}

#endif /* CURATOR_COUCH_LLM_H */
