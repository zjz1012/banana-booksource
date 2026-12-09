#include "bbs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return 0;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return 1;
    }
    return 0;
}

static int board_from_text(const char *model, const char *compatible) {
    const char *parts[2] = {model, compatible};
    int plus = 0;
    int ds = 0;
    for (int i = 0; i < 2; i++) {
        if (!parts[i]) continue;
        if (contains_ci(parts[i], "rg-ds-plus") || contains_ci(parts[i], "rg ds plus") ||
            contains_ci(parts[i], "rgds-plus") || contains_ci(parts[i], "rgds plus")) {
            plus = 1;
        } else if (contains_ci(parts[i], "rg-ds") || contains_ci(parts[i], "rg ds") ||
                   contains_ci(parts[i], "rgds")) {
            ds = 1;
        }
    }
    if (plus) return BBS_BOARD_PLUS;
    if (ds) return BBS_BOARD_RGDS;
    return BBS_BOARD_UNKNOWN;
}

static int tier_from_force(const char *force) {
    if (!force || !force[0]) return 0;
    if (strcmp(force, "static") == 0 || strcmp(force, "1") == 0) return BBS_TIER_STATIC;
    if (strcmp(force, "script") == 0 || strcmp(force, "2") == 0) return BBS_TIER_SCRIPT;
    if (strcmp(force, "webview") == 0 || strcmp(force, "3") == 0) return BBS_TIER_WEBVIEW;
    return 0;
}

void bbs_tier_resolve(const char *model, const char *compatible, long mem_kb,
                      const char *force, BbsTier *out) {
    int forced = tier_from_force(force);
    out->board = board_from_text(model, compatible);
    out->mem_kb = mem_kb;
    if (forced) {
        out->tier = forced;
        out->reason = "BBS_TIER override";
        return;
    }
    int low_mem = mem_kb > 0 && mem_kb <= 1572864L;
    if (out->board == BBS_BOARD_PLUS || low_mem) {
        out->tier = BBS_TIER_STATIC;
        out->reason = out->board == BBS_BOARD_PLUS
                          ? "RG DS Plus keeps the static rule tier"
                          : "memory at or below 1.5 GB keeps the static rule tier";
        return;
    }
    if (out->board == BBS_BOARD_RGDS || mem_kb > 1572864L) {
        out->tier = BBS_TIER_WEBVIEW;
        out->reason = "RG DS with 3 GB opens script rules and a temporary WebKit";
        return;
    }
    out->tier = BBS_TIER_STATIC;
    out->reason = "unknown board, static tier";
}

static char *read_dt(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char buf[256];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n == 0) return NULL;
    buf[n] = 0;
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == '\0') buf[i] = ' ';
    }
    char *s = malloc(n + 1);
    if (!s) return NULL;
    memcpy(s, buf, n + 1);
    return s;
}

int bbs_tier_from_system(BbsTier *out) {
    char *model = read_dt("/proc/device-tree/model");
    char *compat = read_dt("/proc/device-tree/compatible");
    long mem = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[128];
        if (fgets(line, sizeof(line), f) && strncmp(line, "MemTotal:", 9) == 0) {
            mem = atol(line + 9);
        }
        fclose(f);
    }
    const char *force = getenv("BBS_TIER");
    const char *env_model = getenv("BBS_MODEL");
    const char *env_compat = getenv("BBS_COMPATIBLE");
    const char *env_mem = getenv("BBS_MEM_KB");
    if (env_mem && env_mem[0]) mem = atol(env_mem);
    bbs_tier_resolve(env_model ? env_model : model, env_compat ? env_compat : compat, mem, force, out);
    free(model);
    free(compat);
    return BBS_OK;
}
