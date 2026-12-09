#include "bbs.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char *dup_n(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static char *dup_str(const char *s) {
    return dup_n(s, s ? strlen(s) : 0);
}

static void add_attr(BbsNode *n, const char *k, size_t kn, const char *v, size_t vn) {
    n->attr_k = realloc(n->attr_k, (size_t)(n->nattr + 1) * sizeof(char *));
    n->attr_v = realloc(n->attr_v, (size_t)(n->nattr + 1) * sizeof(char *));
    n->attr_k[n->nattr] = dup_n(k, kn);
    n->attr_v[n->nattr] = dup_n(v, vn);
    n->nattr++;
    if (kn == 2 && strncmp(k, "id", 2) == 0) n->id = dup_n(v, vn);
    if (kn == 5 && strncmp(k, "class", 5) == 0) n->cls = dup_n(v, vn);
}

static void add_kid(BbsNode *parent, BbsNode *kid) {
    parent->kids = realloc(parent->kids, (size_t)(parent->nkids + 1) * sizeof(BbsNode *));
    parent->kids[parent->nkids++] = kid;
    kid->parent = parent;
}

static void append_text(BbsNode *n, const char *s, size_t len) {
    if (len == 0) return;
    size_t old = n->text ? strlen(n->text) : 0;
    char *grown = realloc(n->text, old + len + 1);
    if (!grown) return;
    memcpy(grown + old, s, len);
    grown[old + len] = 0;
    n->text = grown;
}

static int istag(const char *p, const char *name) {
    size_t n = strlen(name);
    if (strncasecmp(p, name, n) != 0) return 0;
    return !isalnum((unsigned char)p[n]) && p[n] != '-';
}

BbsNode *bbs_html_parse(const char *html) {
    BbsNode *root = calloc(1, sizeof(*root));
    if (!root) return NULL;
    root->tag = dup_str("#root");
    if (!html) return root;
    BbsNode *stack[64];
    int sp = 0;
    stack[sp++] = root;
    const char *p = html;
    while (*p && sp > 0) {
        if (*p != '<') {
            const char *start = p;
            while (*p && *p != '<') p++;
            append_text(stack[sp - 1], start, (size_t)(p - start));
            continue;
        }
        if (p[1] == '!') {
            if (strncmp(p, "<!--", 4) == 0) {
                const char *end = strstr(p + 4, "-->");
                p = end ? end + 3 : p + strlen(p);
            } else {
                const char *end = strchr(p, '>');
                p = end ? end + 1 : p + strlen(p);
            }
            continue;
        }
        int closing = p[1] == '/';
        const char *t = p + (closing ? 2 : 1);
        while (*t && isspace((unsigned char)*t)) t++;
        const char *name = t;
        while (*t && (isalnum((unsigned char)*t) || *t == '-' || *t == ':')) t++;
        size_t namelen = (size_t)(t - name);
        if (namelen == 0) {
            p++;
            continue;
        }
        if (closing) {
            const char *end = strchr(t, '>');
            p = end ? end + 1 : t;
            for (int i = sp - 1; i > 0; i--) {
                if (strlen(stack[i]->tag) == namelen && strncasecmp(stack[i]->tag, name, namelen) == 0) {
                    sp = i;
                    break;
                }
            }
            continue;
        }
        BbsNode *node = calloc(1, sizeof(*node));
        node->tag = dup_n(name, namelen);
        int self = 0;
        if (istag(name, "br") || istag(name, "hr") || istag(name, "img") || istag(name, "meta") ||
            istag(name, "link") || istag(name, "input")) {
            self = 1;
        }
        while (*t && *t != '>') {
            if (*t == '/') {
                self = 1;
                t++;
                continue;
            }
            if (isspace((unsigned char)*t)) {
                t++;
                continue;
            }
            const char *k = t;
            while (*t && *t != '=' && *t != '>' && *t != '/' && !isspace((unsigned char)*t)) t++;
            size_t kn = (size_t)(t - k);
            while (*t && isspace((unsigned char)*t)) t++;
            if (*t == '=') {
                t++;
                while (*t && isspace((unsigned char)*t)) t++;
                char quote = 0;
                if (*t == '"' || *t == '\'') quote = *t++;
                const char *v = t;
                if (quote) {
                    while (*t && *t != quote) t++;
                } else {
                    while (*t && !isspace((unsigned char)*t) && *t != '>') t++;
                }
                add_attr(node, k, kn, v, (size_t)(t - v));
                if (quote && *t == quote) t++;
            } else if (kn) {
                add_attr(node, k, kn, "", 0);
            }
        }
        if (*t == '>') t++;
        add_kid(stack[sp - 1], node);
        int skip_body = istag(name, "script") || istag(name, "style");
        if (!self && sp < 63) stack[sp++] = node;
        p = t;
        if (skip_body) {
            const char *end = p;
            for (;;) {
                const char *c = strcasestr(end, "</");
                if (!c) {
                    p = p + strlen(p);
                    break;
                }
                const char *n = c + 2;
                while (*n && isspace((unsigned char)*n)) n++;
                if (strncasecmp(n, name, namelen) == 0) {
                    const char *gt = strchr(n, '>');
                    p = gt ? gt + 1 : n;
                    if (sp > 1) sp--;
                    break;
                }
                end = c + 2;
            }
        }
    }
    return root;
}

void bbs_html_free(BbsNode *root) {
    if (!root) return;
    for (int i = 0; i < root->nkids; i++) bbs_html_free(root->kids[i]);
    free(root->kids);
    free(root->tag);
    free(root->id);
    free(root->cls);
    free(root->text);
    for (int i = 0; i < root->nattr; i++) {
        free(root->attr_k[i]);
        free(root->attr_v[i]);
    }
    free(root->attr_k);
    free(root->attr_v);
    free(root);
}

static void emit_add(char **buf, size_t *len, size_t *cap, const char *s) {
    size_t n = strlen(s);
    if (*len + n + 1 > *cap) {
        size_t ncap = *cap ? *cap * 2 : 64;
        while (ncap < *len + n + 1) ncap *= 2;
        char *g = realloc(*buf, ncap);
        if (!g) return;
        *buf = g;
        *cap = ncap;
    }
    memcpy(*buf + *len, s, n);
    *len += n;
    (*buf)[*len] = 0;
}

static void emit_node(const BbsNode *n, char **buf, size_t *len, size_t *cap) {
    int real = n->tag && strcmp(n->tag, "#root") != 0;
    if (real) {
        emit_add(buf, len, cap, "<");
        emit_add(buf, len, cap, n->tag);
        for (int i = 0; i < n->nattr; i++) {
            emit_add(buf, len, cap, " ");
            emit_add(buf, len, cap, n->attr_k[i]);
            emit_add(buf, len, cap, "=\"");
            emit_add(buf, len, cap, n->attr_v[i] ? n->attr_v[i] : "");
            emit_add(buf, len, cap, "\"");
        }
        emit_add(buf, len, cap, ">");
    }
    if (n->text) emit_add(buf, len, cap, n->text);
    for (int i = 0; i < n->nkids; i++) emit_node(n->kids[i], buf, len, cap);
    if (real) {
        emit_add(buf, len, cap, "</");
        emit_add(buf, len, cap, n->tag);
        emit_add(buf, len, cap, ">");
    }
}

char *bbs_html_emit(const BbsNode *n) {
    char *buf = calloc(1, 1);
    size_t len = 0, cap = 1;
    if (n) emit_node(n, &buf, &len, &cap);
    return buf;
}

const char *bbs_node_attr(const BbsNode *n, const char *key) {
    if (!n || !key) return NULL;
    for (int i = 0; i < n->nattr; i++) {
        if (strcasecmp(n->attr_k[i], key) == 0) return n->attr_v[i];
    }
    return NULL;
}
