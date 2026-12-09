#include "bbs.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *skip(const char *p) {
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

static int hex4(const char *p, unsigned *out) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v += (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v += (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v += (unsigned)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static void byte_push(char **buf, size_t *len, size_t *cap, unsigned char c) {
    if (*len + 2 > *cap) {
        size_t ncap = *cap ? *cap * 2 : 32;
        while (ncap < *len + 2) ncap *= 2;
        char *grown = realloc(*buf, ncap);
        if (!grown) return;
        *buf = grown;
        *cap = ncap;
    }
    (*buf)[(*len)++] = (char)c;
    (*buf)[*len] = 0;
}

static void utf8_push(char **buf, size_t *len, size_t *cap, unsigned cp) {
    unsigned char tmp[4];
    int n = 0;
    if (cp < 0x80) {
        tmp[0] = (unsigned char)cp;
        n = 1;
    } else if (cp < 0x800) {
        tmp[0] = (unsigned char)(0xC0 | (cp >> 6));
        tmp[1] = (unsigned char)(0x80 | (cp & 0x3F));
        n = 2;
    } else if (cp < 0x10000) {
        tmp[0] = (unsigned char)(0xE0 | (cp >> 12));
        tmp[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (unsigned char)(0x80 | (cp & 0x3F));
        n = 3;
    } else {
        tmp[0] = (unsigned char)(0xF0 | (cp >> 18));
        tmp[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (unsigned char)(0x80 | (cp & 0x3F));
        n = 4;
    }
    if (*len + (size_t)n + 1 > *cap) {
        size_t ncap = *cap ? *cap * 2 : 32;
        while (ncap < *len + (size_t)n + 1) ncap *= 2;
        char *grown = realloc(*buf, ncap);
        if (!grown) return;
        *buf = grown;
        *cap = ncap;
    }
    memcpy(*buf + *len, tmp, (size_t)n);
    *len += (size_t)n;
    (*buf)[*len] = 0;
}

static char *parse_string(const char **pp, const char **err) {
    const char *p = *pp;
    if (*p != '"') {
        *err = "expected string";
        return NULL;
    }
    p++;
    char *buf = NULL;
    size_t len = 0, cap = 0;
    while (*p && *p != '"') {
        unsigned cp = 0;
        if (*p == '\\') {
            p++;
            switch (*p) {
                case '"':
                case '\\':
                case '/': cp = (unsigned char)*p; p++; break;
                case 'b': cp = '\b'; p++; break;
                case 'f': cp = '\f'; p++; break;
                case 'n': cp = '\n'; p++; break;
                case 'r': cp = '\r'; p++; break;
                case 't': cp = '\t'; p++; break;
                case 'u':
                    if (!hex4(p + 1, &cp)) {
                        *err = "bad unicode escape";
                        free(buf);
                        return NULL;
                    }
                    p += 5;
                    break;
                default:
                    *err = "bad escape";
                    free(buf);
                    return NULL;
            }
        } else {
            byte_push(&buf, &len, &cap, (unsigned char)*p++);
            continue;
        }
        utf8_push(&buf, &len, &cap, cp);
    }
    if (*p != '"') {
        *err = "unterminated string";
        free(buf);
        return NULL;
    }
    if (!buf) {
        buf = calloc(1, 1);
    }
    *pp = p + 1;
    return buf;
}

static BbsJson *parse_value(const char **pp, const char **err);

static BbsJson *make(BbsJsonType t) {
    BbsJson *j = calloc(1, sizeof(*j));
    if (j) j->type = t;
    return j;
}

static BbsJson *parse_value(const char **pp, const char **err) {
    const char *p = skip(*pp);
    if (*p == '"') {
        BbsJson *j = make(BBS_JSON_STR);
        j->str = parse_string(&p, err);
        if (!j->str) {
            free(j);
            return NULL;
        }
        *pp = p;
        return j;
    }
    if (*p == '{') {
        BbsJson *j = make(BBS_JSON_OBJ);
        p++;
        p = skip(p);
        while (*p && *p != '}') {
            char *key = parse_string(&p, err);
            if (!key) {
                bbs_json_free(j);
                return NULL;
            }
            p = skip(p);
            if (*p != ':') {
                *err = "expected colon";
                free(key);
                bbs_json_free(j);
                return NULL;
            }
            p++;
            BbsJson *val = parse_value(&p, err);
            if (!val) {
                free(key);
                bbs_json_free(j);
                return NULL;
            }
            j->keys = realloc(j->keys, (size_t)(j->nobj + 1) * sizeof(char *));
            j->vals = realloc(j->vals, (size_t)(j->nobj + 1) * sizeof(BbsJson *));
            j->keys[j->nobj] = key;
            j->vals[j->nobj] = val;
            j->nobj++;
            p = skip(p);
            if (*p == ',') {
                p++;
                p = skip(p);
            }
        }
        if (*p != '}') {
            *err = "unterminated object";
            bbs_json_free(j);
            return NULL;
        }
        *pp = p + 1;
        return j;
    }
    if (*p == '[') {
        BbsJson *j = make(BBS_JSON_ARR);
        p++;
        p = skip(p);
        while (*p && *p != ']') {
            BbsJson *val = parse_value(&p, err);
            if (!val) {
                bbs_json_free(j);
                return NULL;
            }
            j->arr = realloc(j->arr, (size_t)(j->narr + 1) * sizeof(BbsJson *));
            j->arr[j->narr++] = val;
            p = skip(p);
            if (*p == ',') {
                p++;
                p = skip(p);
            }
        }
        if (*p != ']') {
            *err = "unterminated array";
            bbs_json_free(j);
            return NULL;
        }
        *pp = p + 1;
        return j;
    }
    if (strncmp(p, "true", 4) == 0) {
        BbsJson *j = make(BBS_JSON_BOOL);
        j->b = 1;
        *pp = p + 4;
        return j;
    }
    if (strncmp(p, "false", 5) == 0) {
        BbsJson *j = make(BBS_JSON_BOOL);
        *pp = p + 5;
        return j;
    }
    if (strncmp(p, "null", 4) == 0) {
        *pp = p + 4;
        return make(BBS_JSON_NULL);
    }
    if (*p == '-' || isdigit((unsigned char)*p)) {
        char *end = NULL;
        double n = strtod(p, &end);
        if (end == p) {
            *err = "bad number";
            return NULL;
        }
        BbsJson *j = make(BBS_JSON_NUM);
        j->num = n;
        *pp = end;
        return j;
    }
    *err = "unexpected token";
    return NULL;
}

BbsJson *bbs_json_parse(const char *text, const char **err) {
    static const char *ok = "";
    if (err) *err = ok;
    if (!text) {
        if (err) *err = "empty";
        return NULL;
    }
    if ((unsigned char)text[0] == 0xEF) text += 3;
    const char *p = text;
    const char *local = ok;
    BbsJson *j = parse_value(&p, &local);
    if (!j && err) *err = local;
    return j;
}

void bbs_json_free(BbsJson *j) {
    if (!j) return;
    free(j->str);
    for (int i = 0; i < j->narr; i++) bbs_json_free(j->arr[i]);
    free(j->arr);
    for (int i = 0; i < j->nobj; i++) {
        free(j->keys[i]);
        bbs_json_free(j->vals[i]);
    }
    free(j->keys);
    free(j->vals);
    free(j);
}

const BbsJson *bbs_json_get(const BbsJson *obj, const char *key) {
    if (!obj || obj->type != BBS_JSON_OBJ || !key) return NULL;
    for (int i = 0; i < obj->nobj; i++) {
        if (strcmp(obj->keys[i], key) == 0) return obj->vals[i];
    }
    return NULL;
}

const char *bbs_json_str(const BbsJson *j) {
    if (!j || j->type != BBS_JSON_STR) return NULL;
    return j->str ? j->str : "";
}
