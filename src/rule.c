#include "bbs.h"

#include <ctype.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup_str(const char *s) {
    size_t n = s ? strlen(s) : 0;
    char *d = malloc(n + 1);
    if (!d) return NULL;
    if (n) memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static int has_ci(const char *s, const char *lit) {
    return s && strcasestr(s, lit) != NULL;
}

int bbs_rule_min_tier(const char *rule) {
    if (!rule || !rule[0]) return BBS_TIER_STATIC;
    if (has_ci(rule, "webview")) return BBS_TIER_WEBVIEW;
    if (strstr(rule, "@js:") || strstr(rule, "<js>") || strstr(rule, "<js ")) return BBS_TIER_SCRIPT;
    const char *p = rule;
    while ((p = strstr(p, "{{")) != NULL) {
        const char *end = strstr(p + 2, "}}");
        if (!end) return BBS_TIER_SCRIPT;
        const char *body = p + 2;
        size_t n = (size_t)(end - body);
        int plain = n > 0;
        for (size_t i = 0; i < n; i++) {
            char c = body[i];
            if (!(isalnum((unsigned char)c) || c == '_')) plain = 0;
        }
        if (!plain) return BBS_TIER_SCRIPT;
        p = end + 2;
    }
    return BBS_TIER_STATIC;
}

static int class_has(const char *cls, const char *want) {
    if (!cls || !want) return 0;
    size_t n = strlen(want);
    for (const char *p = cls; *p;) {
        while (*p == ' ') p++;
        if (strncmp(p, want, n) == 0 && (p[n] == 0 || p[n] == ' ')) return 1;
        while (*p && *p != ' ') p++;
    }
    return 0;
}

typedef struct {
    char *tag;
    char *id;
    char *cls;
} SimpleSel;

static void free_simple(SimpleSel *s) {
    free(s->tag);
    free(s->id);
    free(s->cls);
}

static void append_token(char *dest, size_t cap, size_t *used, char ch) {
    if (*used + 1 < cap) dest[(*used)++] = ch;
    dest[*used] = 0;
}

static int parse_simple(const char **pp, SimpleSel *out) {
    memset(out, 0, sizeof(*out));
    const char *p = *pp;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p || *p == '@') return 0;
    char tag[64] = {0};
    char id[64] = {0};
    char cls[128] = {0};
    size_t ti = 0, ii = 0, ci = 0;
    if (*p == '*') {
        p++;
    } else if (isalnum((unsigned char)*p)) {
        while (*p && (isalnum((unsigned char)*p) || *p == '-' || *p == ':')) {
            append_token(tag, sizeof(tag), &ti, *p++);
        }
    }
    while (*p == '#' || *p == '.') {
        char kind = *p++;
        char *dest = kind == '#' ? id : cls;
        size_t cap = kind == '#' ? sizeof(id) : sizeof(cls);
        size_t *used = kind == '#' ? &ii : &ci;
        if (kind == '.' && *used && dest[*used - 1] != ' ') append_token(dest, cap, used, ' ');
        while (*p && (isalnum((unsigned char)*p) || *p == '-' || *p == '_')) {
            append_token(dest, cap, used, *p++);
        }
    }
    if (!tag[0] && !id[0] && !cls[0]) return 0;
    if (tag[0]) out->tag = dup_str(tag);
    if (id[0]) out->id = dup_str(id);
    if (cls[0]) out->cls = dup_str(cls);
    *pp = p;
    return 1;
}

static int node_matches(const BbsNode *n, const SimpleSel *s) {
    if (s->tag && strcasecmp(n->tag, s->tag) != 0) return 0;
    if (s->id && (!n->id || strcmp(n->id, s->id) != 0)) return 0;
    if (s->cls) {
        char buf[128];
        snprintf(buf, sizeof(buf), "%s", s->cls);
        for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
            if (!class_has(n->cls, tok)) return 0;
        }
    }
    return 1;
}

static void collect(const BbsNode *n, const SimpleSel *sels, int ns, int depth, const BbsNode **hits, int *nh, int cap) {
    if (*nh >= cap) return;
    if (depth == ns) {
        hits[(*nh)++] = n;
        return;
    }
    for (int i = 0; i < n->nkids; i++) {
        if (node_matches(n->kids[i], &sels[depth])) {
            collect(n->kids[i], sels, ns, depth + 1, hits, nh, cap);
        } else if (depth == 0) {
            collect(n->kids[i], sels, ns, 0, hits, nh, cap);
        } else {
            collect(n->kids[i], sels, ns, depth, hits, nh, cap);
        }
    }
}

static void all_text(const BbsNode *n, char **buf, size_t *len, size_t *cap) {
    if (n->text && n->text[0]) {
        size_t add = strlen(n->text);
        if (*len + add + 2 > *cap) {
            size_t ncap = *cap ? *cap * 2 : 64;
            while (ncap < *len + add + 2) ncap *= 2;
            char *g = realloc(*buf, ncap);
            if (!g) return;
            *buf = g;
            *cap = ncap;
        }
        if (*len && (*buf)[*len - 1] != '\n') {
            (*buf)[(*len)++] = '\n';
        }
        memcpy(*buf + *len, n->text, add);
        *len += add;
        (*buf)[*len] = 0;
    }
    for (int i = 0; i < n->nkids; i++) all_text(n->kids[i], buf, len, cap);
}

static char *trim_copy(const char *s) {
    if (!s) return dup_str("");
    while (*s && isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) n--;
    char *d = dup_str("");
    free(d);
    d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static char *apply_hash(const char *text, const char *pattern, const char *repl) {
    regex_t re;
    if (regcomp(&re, pattern, REG_EXTENDED) != 0) return dup_str(text);
    char *out = calloc(1, 1);
    size_t len = 0, cap = 1;
    const char *p = text ? text : "";
    regmatch_t m;
    while (*p && regexec(&re, p, 1, &m, 0) == 0 && m.rm_so >= 0) {
        size_t before = (size_t)m.rm_so;
        size_t rlen = repl ? strlen(repl) : 0;
        size_t need = len + before + rlen + 1;
        if (need > cap) {
            size_t ncap = cap * 2;
            while (ncap < need) ncap *= 2;
            char *g = realloc(out, ncap);
            if (!g) break;
            out = g;
            cap = ncap;
        }
        memcpy(out + len, p, before);
        len += before;
        if (rlen) memcpy(out + len, repl, rlen);
        len += rlen;
        out[len] = 0;
        if (m.rm_eo == 0) {
            p++;
            continue;
        }
        p += m.rm_eo;
    }
    size_t rest = strlen(p);
    char *g = realloc(out, len + rest + 1);
    if (g) {
        out = g;
        memcpy(out + len, p, rest + 1);
    }
    regfree(&re);
    return out;
}

static void split_replace(const char *rule, char **base, char **pat, char **repl) {
    *base = dup_str(rule ? rule : "");
    *pat = NULL;
    *repl = NULL;
    char *first = strstr(*base, "##");
    if (!first) return;
    char *second = strstr(first + 2, "##");
    if (!second) return;
    *pat = dup_str("");
    free(*pat);
    *pat = malloc((size_t)(second - (first + 2)) + 1);
    memcpy(*pat, first + 2, (size_t)(second - (first + 2)));
    (*pat)[second - (first + 2)] = 0;
    *repl = dup_str(second + 2);
    *first = 0;
}

static int select_nodes(BbsNode *scope, const char *sel, const BbsNode **hits, int cap) {
    SimpleSel sels[8];
    int ns = 0;
    const char *p = sel;
    while (*p && ns < 8) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == '@') break;
        if (!parse_simple(&p, &sels[ns])) break;
        ns++;
    }
    int nh = 0;
    if (ns == 0) {
        hits[nh++] = scope;
    } else {
        collect(scope, sels, ns, 0, hits, &nh, cap);
    }
    for (int i = 0; i < ns; i++) free_simple(&sels[i]);
    return nh;
}

static char *node_extract(const BbsNode *n, const char *attr) {
    if (!attr || strcmp(attr, "text") == 0 || strcmp(attr, "html") == 0 || attr[0] == 0) {
        char *buf = NULL;
        size_t len = 0, cap = 0;
        all_text(n, &buf, &len, &cap);
        if (!buf) buf = dup_str("");
        char *trimmed = trim_copy(buf);
        free(buf);
        return trimmed;
    }
    const char *v = bbs_node_attr(n, attr);
    return dup_str(v ? v : "");
}

static char *join_hits(const BbsNode **hits, int nh, const char *attr) {
    char *out = calloc(1, 1);
    size_t len = 0;
    for (int i = 0; i < nh; i++) {
        char *piece = node_extract(hits[i], attr);
        size_t pl = piece ? strlen(piece) : 0;
        if (pl == 0) {
            free(piece);
            continue;
        }
        size_t extra = pl + (len ? 1 : 0);
        char *g = realloc(out, len + extra + 1);
        if (!g) {
            free(piece);
            break;
        }
        out = g;
        if (len) out[len++] = '\n';
        memcpy(out + len, piece, pl);
        len += pl;
        out[len] = 0;
        free(piece);
    }
    return out;
}

static const BbsJson *json_step(const BbsJson *cur, const char *seg, size_t n) {
    if (!cur) return NULL;
    if (n >= 2 && seg[0] == '[') {
        if (!isdigit((unsigned char)seg[1])) return NULL;
        int idx = atoi(seg + 1);
        if (cur->type != BBS_JSON_ARR || idx < 0 || idx >= cur->narr) return NULL;
        return cur->arr[idx];
    }
    if (cur->type != BBS_JSON_OBJ) return NULL;
    char key[128];
    if (n >= sizeof(key)) n = sizeof(key) - 1;
    memcpy(key, seg, n);
    key[n] = 0;
    return bbs_json_get(cur, key);
}

static char *json_apply(const char *path, const char *doc) {
    const char *err = NULL;
    BbsJson *root = bbs_json_parse(doc, &err);
    if (!root) return NULL;
    const char *p = path;
    if (*p == '$') p++;
    const BbsJson *cur = root;
    while (*p && cur) {
        if (*p == '.') p++;
        if (*p == '[') {
            const char *end = strchr(p, ']');
            if (!end) break;
            cur = json_step(cur, p, (size_t)(end - p + 1));
            p = end + 1;
            continue;
        }
        const char *start = p;
        while (*p && *p != '.' && *p != '[') p++;
        if (p == start) break;
        cur = json_step(cur, start, (size_t)(p - start));
    }
    char *out = NULL;
    if (cur && cur->type == BBS_JSON_STR) out = dup_str(cur->str);
    else if (cur && cur->type == BBS_JSON_NUM) {
        out = malloc(64);
        snprintf(out, 64, "%.0f", cur->num);
    }
    bbs_json_free(root);
    return out;
}

static int doc_is_json(const char *doc) {
    if (!doc) return 0;
    while (*doc && isspace((unsigned char)*doc)) doc++;
    return *doc == '{' || *doc == '[';
}

int bbs_rule_apply(const char *rule, const char *doc, int tier, char **out, const char **err) {
    if (err) *err = "";
    if (out) *out = NULL;
    int need = bbs_rule_min_tier(rule);
    if (need > tier) {
        if (err) *err = need >= BBS_TIER_WEBVIEW ? "source needs WebKit" : "source needs the script tier";
        return need >= BBS_TIER_WEBVIEW ? BBS_ERR_TIER : BBS_ERR_TIER;
    }
    if (need >= BBS_TIER_SCRIPT) {
        if (err) *err = "script tier is enabled, QuickJS is not linked in this build";
        return BBS_ERR_ENGINE;
    }
    char *base = NULL, *pat = NULL, *repl = NULL;
    split_replace(rule ? rule : "", &base, &pat, &repl);
    char *text = NULL;
    if (doc_is_json(doc) || (base[0] == '$')) {
        text = json_apply(base, doc);
    } else {
        BbsNode *root = bbs_html_parse(doc ? doc : "");
        const char *at = strrchr(base, '@');
        char *sel = dup_str(base);
        const char *attr = "text";
        if (at && at != base) {
            sel[at - base] = 0;
            attr = at + 1;
        }
        const BbsNode *hits[64];
        int nh = select_nodes(root, sel, hits, 64);
        text = join_hits(hits, nh, attr);
        free(sel);
        bbs_html_free(root);
    }
    if (!text) text = dup_str("");
    if (pat) {
        char *replaced = apply_hash(text, pat, repl ? repl : "");
        free(text);
        text = replaced;
    }
    free(base);
    free(pat);
    free(repl);
    if (out) *out = text;
    else free(text);
    return BBS_OK;
}

int bbs_rule_list(const char *list_rule, const char *html, int tier, char ***items_html, int *count, const char **err) {
    if (items_html) *items_html = NULL;
    if (count) *count = 0;
    int need = bbs_rule_min_tier(list_rule);
    if (need > tier) {
        if (err) *err = "list rule is above this device tier";
        return BBS_ERR_TIER;
    }
    if (need >= BBS_TIER_SCRIPT) {
        if (err) *err = "script tier is enabled, QuickJS is not linked in this build";
        return BBS_ERR_ENGINE;
    }
    BbsNode *root = bbs_html_parse(html ? html : "");
    const BbsNode *hits[64];
    int nh = select_nodes(root, list_rule ? list_rule : "", hits, 64);
    char **items = calloc((size_t)(nh > 0 ? nh : 1), sizeof(char *));
    int kept = 0;
    for (int i = 0; i < nh; i++) {
        char *html_item = bbs_html_emit(hits[i]);
        if (!html_item) continue;
        items[kept++] = html_item;
    }
    bbs_html_free(root);
    if (items_html) *items_html = items;
    else {
        for (int i = 0; i < kept; i++) free(items[i]);
        free(items);
    }
    if (count) *count = kept;
    return BBS_OK;
}
