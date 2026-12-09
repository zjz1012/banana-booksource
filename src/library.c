#include "bbs.h"

#include <ctype.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n + 1);
    return d;
}

static const char *nz(const char *s) { return s ? s : ""; }

void bbs_library_init(BbsLibrary *lib) {
    memset(lib, 0, sizeof(*lib));
    lib->font = 22;
    lib->gap = 8;
    lib->paper = dup_str("paper");
    lib->next_id = 1;
}

static void free_chapter(BbsChapter *c) {
    free(c->name);
    free(c->url);
    free(c->text);
}

static void free_book(BbsBook *b) {
    free(b->name);
    free(b->author);
    free(b->cover);
    free(b->intro);
    free(b->source_url);
    free(b->book_url);
    for (int i = 0; i < b->nchapters; i++) free_chapter(&b->chapters[i]);
    free(b->chapters);
    free(b->marks);
}

void bbs_library_free(BbsLibrary *lib) {
    if (!lib) return;
    bbs_source_free(lib->sources, lib->nsources);
    for (int i = 0; i < lib->nbooks; i++) free_book(&lib->books[i]);
    free(lib->books);
    for (int i = 0; i < lib->nreplaces; i++) {
        free(lib->replaces[i].pattern);
        free(lib->replaces[i].replacement);
    }
    free(lib->replaces);
    free(lib->paper);
    memset(lib, 0, sizeof(*lib));
}

static int rules_over(int tier, const char **rules, int n) {
    for (int i = 0; i < n; i++) {
        if (rules[i] && bbs_rule_min_tier(rules[i]) > tier) return 1;
    }
    return 0;
}

static int search_over(const BbsSource *s, int tier) {
    const char *rules[] = {s->search_url, s->book_list, s->name_rule, s->author_rule,
                           s->book_url_rule, s->cover_rule, s->intro_rule};
    return rules_over(tier, rules, 7);
}

static int read_over(const BbsSource *s, int tier) {
    const char *rules[] = {s->chapter_list, s->chapter_name, s->chapter_url, s->content_rule};
    return rules_over(tier, rules, 4);
}

static int explore_over(const BbsSource *s, int tier) {
    const char *rules[] = {s->explore_url, s->explore_list, s->explore_name, s->explore_author,
                           s->explore_book_url, s->explore_cover, s->explore_intro};
    return rules_over(tier, rules, 7);
}

static const BbsSource *find_source(const BbsLibrary *lib, const char *url) {
    if (!url) return NULL;
    for (int i = 0; i < lib->nsources; i++) {
        if (lib->sources[i].url && strcmp(lib->sources[i].url, url) == 0) return &lib->sources[i];
    }
    return NULL;
}

static char *url_encode(const char *s) {
    static const char *hex = "0123456789ABCDEF";
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        n += (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') ? 1 : 3;
    }
    char *d = malloc(n + 1);
    if (!d) return NULL;
    char *w = d;
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') *w++ = (char)*p;
        else {
            *w++ = '%';
            *w++ = hex[*p >> 4];
            *w++ = hex[*p & 15];
        }
    }
    *w = 0;
    return d;
}

static char *replace_token(const char *tmpl, const char *token, const char *value) {
    const char *found = strstr(tmpl, token);
    if (!found) return dup_str(tmpl);
    size_t tn = strlen(token);
    size_t vn = strlen(value ? value : "");
    size_t left = (size_t)(found - tmpl);
    char *d = malloc(strlen(tmpl) - tn + vn + 1);
    if (!d) return NULL;
    memcpy(d, tmpl, left);
    memcpy(d + left, value ? value : "", vn);
    strcpy(d + left + vn, found + tn);
    return d;
}

int bbs_abs_url(const char *base, const char *ref, char **out) {
    if (out) *out = NULL;
    if (!ref || !ref[0]) return BBS_ERR_RULE;
    if (strstr(ref, "://")) {
        if (out) *out = dup_str(ref);
        return BBS_OK;
    }
    if (!base || !strstr(base, "://")) return BBS_ERR_RULE;
    const char *scheme = base;
    const char *slash = strstr(base, "://");
    const char *host = slash + 3;
    const char *path = strchr(host, '/');
    size_t origin = path ? (size_t)(path - scheme) : strlen(scheme);
    if (ref[0] == '/') {
        char *d = malloc(origin + strlen(ref) + 1);
        if (!d) return BBS_ERR_IO;
        memcpy(d, scheme, origin);
        strcpy(d + origin, ref);
        if (out) *out = d;
        else free(d);
        return BBS_OK;
    }
    const char *dir = path ? path : "/";
    const char *cut = strrchr(dir, '/');
    size_t prefix = path ? (size_t)(cut - scheme + 1) : origin;
    char *d = malloc(prefix + strlen(ref) + 2);
    if (!d) return BBS_ERR_IO;
    memcpy(d, scheme, prefix);
    if (prefix == origin) d[prefix++] = '/';
    strcpy(d + prefix, ref);
    if (out) *out = d;
    return BBS_OK;
}

int bbs_search_url(const BbsSource *src, const char *key, char **url, const char **err) {
    if (url) *url = NULL;
    if (!src || !src->search_url || !src->search_url[0]) {
        if (err) *err = "source has no search url";
        return BBS_ERR_RULE;
    }
    char *enc = url_encode(key ? key : "");
    char *once = replace_token(src->search_url, "{{key}}", enc);
    char *tmpl = replace_token(once ? once : "", "{{page}}", "1");
    free(enc);
    free(once);
    int rc = bbs_abs_url(src->url, tmpl, url);
    free(tmpl);
    if (rc != BBS_OK && err) *err = "cannot build search url";
    return rc;
}

static char *field_of(const char *rule, const char *doc, int tier) {
    if (!rule || !rule[0]) return NULL;
    char *out = NULL;
    const char *err = NULL;
    if (bbs_rule_apply(rule, doc, tier, &out, &err) != BBS_OK) {
        free(out);
        return NULL;
    }
    return out;
}

static int collect(const BbsSource *src, int tier, const char *page_url, const char *html,
                   const char *list_rule, const char *name_rule, const char *author_rule,
                   const char *book_rule, const char *cover_rule, const char *intro_rule,
                   BbsCandidate **out, int *count, const char **err) {
    if (out) *out = NULL;
    if (count) *count = 0;
    char **items = NULL;
    int n = 0;
    int rc = bbs_rule_list(list_rule, html, tier, &items, &n, err);
    if (rc != BBS_OK) return rc;
    BbsCandidate *hits = calloc((size_t)(n > 0 ? n : 1), sizeof(BbsCandidate));
    int kept = 0;
    for (int i = 0; i < n; i++) {
        char *name = field_of(name_rule, items[i], tier);
        char *book = field_of(book_rule, items[i], tier);
        char *abs = NULL;
        if (book) bbs_abs_url(page_url, book, &abs);
        if (name && name[0] && abs) {
            hits[kept].name = name;
            hits[kept].author = field_of(author_rule, items[i], tier);
            hits[kept].book_url = abs;
            hits[kept].cover = field_of(cover_rule, items[i], tier);
            hits[kept].intro = field_of(intro_rule, items[i], tier);
            hits[kept].source_url = dup_str(src->url);
            hits[kept].source_name = dup_str(src->name);
            kept++;
            free(book);
        } else {
            free(name);
            free(book);
            free(abs);
        }
        free(items[i]);
    }
    free(items);
    if (out) *out = hits;
    else bbs_candidates_free(hits, kept);
    if (count) *count = kept;
    return BBS_OK;
}

void bbs_candidates_free(BbsCandidate *hits, int count) {
    if (!hits) return;
    for (int i = 0; i < count; i++) {
        free(hits[i].name);
        free(hits[i].author);
        free(hits[i].book_url);
        free(hits[i].cover);
        free(hits[i].intro);
        free(hits[i].source_url);
        free(hits[i].source_name);
    }
    free(hits);
}

int bbs_search(const BbsLibrary *lib, int tier, const char *key, BbsGet get, void *ctx,
               BbsCandidate **out, int *count, const char **err) {
    if (out) *out = NULL;
    if (count) *count = 0;
    if (!get) {
        if (err) *err = "no fetch";
        return BBS_ERR_IO;
    }
    BbsCandidate *all = NULL;
    int nall = 0;
    int saw = 0;
    int blocked = 0;
    for (int i = 0; i < lib->nsources; i++) {
        const BbsSource *s = &lib->sources[i];
        if (!s->enabled) continue;
        if (search_over(s, tier)) {
            blocked++;
            continue;
        }
        char *url = NULL;
        if (bbs_search_url(s, key, &url, err) != BBS_OK) {
            free(url);
            continue;
        }
        char *body = NULL;
        int rc = get(url, &body, ctx);
        if (rc != BBS_OK || !body) {
            free(url);
            free(body);
            continue;
        }
        saw++;
        BbsCandidate *hits = NULL;
        int n = 0;
        rc = collect(s, tier, url, body, s->book_list, s->name_rule, s->author_rule, s->book_url_rule,
                     s->cover_rule, s->intro_rule, &hits, &n, err);
        free(url);
        free(body);
        if (rc != BBS_OK) {
            bbs_candidates_free(all, nall);
            return rc;
        }
        BbsCandidate *grown = realloc(all, (size_t)(nall + n) * sizeof(BbsCandidate));
        if (!grown && n > 0) {
            bbs_candidates_free(hits, n);
            bbs_candidates_free(all, nall);
            return BBS_ERR_IO;
        }
        all = grown ? grown : all;
        if (n > 0) memcpy(all + nall, hits, (size_t)n * sizeof(BbsCandidate));
        nall += n;
        free(hits);
    }
    if (saw == 0 && blocked > 0) {
        if (err) *err = "enabled sources are above this device tier";
        return BBS_ERR_TIER;
    }
    if (out) *out = all;
    else bbs_candidates_free(all, nall);
    if (count) *count = nall;
    return BBS_OK;
}

int bbs_explore(const BbsLibrary *lib, int source_index, int tier, BbsGet get, void *ctx,
                BbsCandidate **out, int *count, const char **err) {
    if (out) *out = NULL;
    if (count) *count = 0;
    if (source_index < 0 || source_index >= lib->nsources) {
        if (err) *err = "no such source";
        return BBS_ERR_RULE;
    }
    const BbsSource *s = &lib->sources[source_index];
    if (!s->explore_url || !s->explore_url[0] || !s->explore_list) {
        if (err) *err = "source has no explore rule";
        return BBS_ERR_RULE;
    }
    if (explore_over(s, tier)) {
        if (err) *err = "explore rule is above this device tier";
        return BBS_ERR_TIER;
    }
    char *once = replace_token(s->explore_url, "{{page}}", "1");
    char *url = NULL;
    int rc = bbs_abs_url(s->url, once, &url);
    free(once);
    if (rc != BBS_OK) {
        if (err) *err = "cannot build explore url";
        return rc;
    }
    char *body = NULL;
    rc = get(url, &body, ctx);
    if (rc != BBS_OK || !body) {
        free(url);
        free(body);
        if (err) *err = "explore fetch failed";
        return BBS_ERR_IO;
    }
    rc = collect(s, tier, url, body, s->explore_list, s->explore_name, s->explore_author, s->explore_book_url,
                 s->explore_cover, s->explore_intro, out, count, err);
    free(url);
    free(body);
    return rc;
}

static int toc_from(const BbsSource *src, int tier, const char *page_url, const char *html,
                    BbsChapter **out, int *count, const char **err) {
    if (out) *out = NULL;
    if (count) *count = 0;
    if (read_over(src, tier)) {
        if (err) *err = "toc rule is above this device tier";
        return BBS_ERR_TIER;
    }
    char **items = NULL;
    int n = 0;
    int rc = bbs_rule_list(src->chapter_list, html, tier, &items, &n, err);
    if (rc != BBS_OK) return rc;
    BbsChapter *chs = calloc((size_t)(n > 0 ? n : 1), sizeof(BbsChapter));
    int kept = 0;
    for (int i = 0; i < n; i++) {
        char *name = field_of(src->chapter_name, items[i], tier);
        char *href = field_of(src->chapter_url, items[i], tier);
        char *abs = NULL;
        if (href) bbs_abs_url(page_url, href, &abs);
        if (name && name[0] && abs) {
            chs[kept].name = name;
            chs[kept].url = abs;
            kept++;
        } else {
            free(name);
            free(abs);
        }
        free(href);
        free(items[i]);
    }
    free(items);
    if (kept == 0) {
        free(chs);
        if (err) *err = "toc is empty";
        return BBS_ERR_RULE;
    }
    if (out) *out = chs;
    if (count) *count = kept;
    return BBS_OK;
}

static char *apply_one_replace(const char *text, const char *pattern, const char *repl) {
    if (!text) return dup_str("");
    if (!pattern || !pattern[0]) return dup_str(text);
    regex_t re;
    int use_re = regcomp(&re, pattern, REG_EXTENDED) == 0;
    if (!use_re) {
        size_t pn = strlen(pattern);
        size_t rn = strlen(repl ? repl : "");
        size_t cap = strlen(text) + 1;
        char *d = malloc(cap);
        size_t w = 0;
        const char *p = text;
        while (*p) {
            if (strncmp(p, pattern, pn) == 0) {
                if (w + rn + 1 > cap) {
                    cap = cap * 2 + rn + 1;
                    char *g = realloc(d, cap);
                    if (!g) {
                        free(d);
                        return NULL;
                    }
                    d = g;
                }
                memcpy(d + w, repl ? repl : "", rn);
                w += rn;
                p += pn;
            } else {
                if (w + 2 > cap) {
                    cap *= 2;
                    char *g = realloc(d, cap);
                    if (!g) {
                        free(d);
                        return NULL;
                    }
                    d = g;
                }
                d[w++] = *p++;
            }
        }
        d[w] = 0;
        return d;
    }
    char *d = dup_str("");
    const char *p = text;
    while (*p) {
        regmatch_t m;
        if (regexec(&re, p, 1, &m, 0) != 0) {
            char *joined = malloc(strlen(d) + strlen(p) + 1);
            if (!joined) {
                regfree(&re);
                free(d);
                return NULL;
            }
            strcpy(joined, d);
            strcat(joined, p);
            free(d);
            d = joined;
            break;
        }
        if (m.rm_so < 0) break;
        size_t before = (size_t)m.rm_so;
        size_t rn = strlen(repl ? repl : "");
        size_t match_n = (size_t)(m.rm_eo - m.rm_so);
        char *joined = malloc(strlen(d) + before + rn + 1);
        if (!joined) {
            regfree(&re);
            free(d);
            return NULL;
        }
        strcpy(joined, d);
        memcpy(joined + strlen(joined), p, before);
        joined[strlen(d) + before] = 0;
        strcat(joined, repl ? repl : "");
        free(d);
        d = joined;
        p += before + match_n;
        if (match_n == 0) {
            if (!*p) break;
            size_t n = strlen(d);
            char *g = realloc(d, n + 2);
            if (!g) {
                regfree(&re);
                free(d);
                return NULL;
            }
            d = g;
            d[n] = *p++;
            d[n + 1] = 0;
        }
    }
    regfree(&re);
    return d;
}

static char *purify(const BbsLibrary *lib, char *text) {
    for (int i = 0; i < lib->nreplaces; i++) {
        char *next = apply_one_replace(text, lib->replaces[i].pattern, lib->replaces[i].replacement);
        free(text);
        text = next ? next : dup_str("");
    }
    return text;
}

static char *content_of(const BbsLibrary *lib, const BbsSource *src, int tier, const char *html, const char **err) {
    char *text = NULL;
    int rc = bbs_rule_apply(src->content_rule ? src->content_rule : "", html, tier, &text, err);
    if (rc != BBS_OK) {
        free(text);
        return NULL;
    }
    return purify(lib, text);
}

int bbs_library_add(BbsLibrary *lib, const BbsCandidate *hit, int tier, BbsGet get, void *ctx, const char **err) {
    const BbsSource *src = find_source(lib, hit ? hit->source_url : NULL);
    if (!src || !hit) {
        if (err) *err = "book has no source";
        return BBS_ERR_RULE;
    }
    if (read_over(src, tier)) {
        if (err) *err = "this source cannot open on this device";
        return BBS_ERR_TIER;
    }
    if (src->content_rule && bbs_rule_min_tier(src->content_rule) >= BBS_TIER_SCRIPT) {
        if (err) *err = "script tier is enabled, QuickJS is not linked in this build";
        return BBS_ERR_ENGINE;
    }
    char *html = NULL;
    if (!get || get(hit->book_url, &html, ctx) != BBS_OK || !html) {
        free(html);
        if (err) *err = "book page fetch failed";
        return BBS_ERR_IO;
    }
    BbsChapter *chs = NULL;
    int n = 0;
    int rc = toc_from(src, tier, hit->book_url, html, &chs, &n, err);
    free(html);
    if (rc != BBS_OK) return rc;
    BbsBook *grown = realloc(lib->books, (size_t)(lib->nbooks + 1) * sizeof(BbsBook));
    if (!grown) {
        for (int i = 0; i < n; i++) free_chapter(&chs[i]);
        free(chs);
        return BBS_ERR_IO;
    }
    lib->books = grown;
    BbsBook *b = &lib->books[lib->nbooks++];
    memset(b, 0, sizeof(*b));
    b->id = lib->next_id++;
    b->name = dup_str(hit->name);
    b->author = dup_str(hit->author);
    b->cover = dup_str(hit->cover);
    b->intro = dup_str(hit->intro);
    b->source_url = dup_str(hit->source_url);
    b->book_url = dup_str(hit->book_url);
    b->chapters = chs;
    b->nchapters = n;
    return BBS_OK;
}

static int is_heading(const char *line) {
    if (strncmp(line, "第", 3) == 0 && (strstr(line, "章") || strstr(line, "回") || strstr(line, "节"))) return 1;
    if (strncmp(line, "Chapter", 7) == 0 || strncmp(line, "CHAPTER", 7) == 0) return 1;
    return 0;
}

int bbs_library_add_txt(BbsLibrary *lib, const char *path, const char **err) {
    char *raw = bbs_read_file(path, err);
    if (!raw) return BBS_ERR_IO;
    char *text = raw;
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) text += 3;
    int headings = 0;
    for (char *p = text; *p;) {
        char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        char *line = dup_str("");
        line = realloc(line, n + 1);
        memcpy(line, p, n);
        line[n] = 0;
        if (line[n > 0 ? n - 1 : 0] == '\r' && n > 0) line[n - 1] = 0;
        if (is_heading(line)) headings++;
        free(line);
        if (!nl) break;
        p = nl + 1;
    }
    BbsChapter *chs = NULL;
    int nch = 0;
    if (headings < 2) {
        chs = calloc(1, sizeof(BbsChapter));
        chs[0].name = dup_str("正文");
        chs[0].text = dup_str(text);
        nch = 1;
    } else {
        chs = calloc((size_t)headings, sizeof(BbsChapter));
        char *cur_name = NULL;
        char *cur = dup_str("");
        for (char *p = text; *p;) {
            char *nl = strchr(p, '\n');
            size_t n = nl ? (size_t)(nl - p) : strlen(p);
            char *line = malloc(n + 1);
            memcpy(line, p, n);
            line[n] = 0;
            if (n && line[n - 1] == '\r') line[n - 1] = 0;
            if (is_heading(line)) {
                if (cur_name) {
                    chs[nch].name = cur_name;
                    chs[nch].text = cur;
                    nch++;
                    cur = dup_str("");
                } else free(cur), cur = dup_str("");
                cur_name = dup_str(line);
            } else if (cur_name) {
                char *g = malloc(strlen(cur) + strlen(line) + 2);
                strcpy(g, cur);
                if (cur[0]) strcat(g, "\n");
                strcat(g, line);
                free(cur);
                cur = g;
            }
            free(line);
            if (!nl) break;
            p = nl + 1;
        }
        if (cur_name) {
            chs[nch].name = cur_name;
            chs[nch].text = cur;
            nch++;
        } else free(cur);
    }
    free(raw);
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    BbsBook *grown = realloc(lib->books, (size_t)(lib->nbooks + 1) * sizeof(BbsBook));
    if (!grown) return BBS_ERR_IO;
    lib->books = grown;
    BbsBook *b = &lib->books[lib->nbooks++];
    memset(b, 0, sizeof(*b));
    b->id = lib->next_id++;
    b->local_txt = 1;
    b->name = dup_str(base);
    b->chapters = chs;
    b->nchapters = nch;
    return BBS_OK;
}

static int utf8_len(const char *s) {
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if ((*p & 0xC0) != 0x80) n++;
    }
    return n;
}

static int cap_for(int font, int gap) {
    if (font < 16) font = 16;
    if (font > 40) font = 40;
    if (gap < 0) gap = 0;
    if (gap > 24) gap = 24;
    int cols = 560 / font;
    if (cols < 8) cols = 8;
    int lines = 400 / (font + gap);
    if (lines < 4) lines = 4;
    return cols * lines;
}

static const char *skip_cp(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    if ((*p & 0x80) == 0) return s + 1;
    if ((*p & 0xE0) == 0xC0) return s + 2;
    if ((*p & 0xF0) == 0xE0) return s + 3;
    if ((*p & 0xF8) == 0xF0) return s + 4;
    return s + 1;
}

int bbs_page_slice(const char *text, int font, int gap, int page, char **out, int *npages) {
    if (out) *out = NULL;
    int cap = cap_for(font, gap);
    int total = utf8_len(text);
    int pages = total == 0 ? 1 : (total + cap - 1) / cap;
    if (npages) *npages = pages;
    if (page < 0 || page >= pages) return BBS_ERR_RULE;
    int skip = page * cap;
    const char *p = text ? text : "";
    for (int i = 0; i < skip && *p; i++) p = skip_cp(p);
    const char *start = p;
    for (int i = 0; i < cap && *p; i++) p = skip_cp(p);
    size_t n = (size_t)(p - start);
    char *d = malloc(n + 1);
    if (!d) return BBS_ERR_IO;
    memcpy(d, start, n);
    d[n] = 0;
    if (out) *out = d;
    else free(d);
    return BBS_OK;
}

int bbs_book_turn(BbsBook *book, int font, int gap, int delta) {
    if (!book || book->chapter < 0 || book->chapter >= book->nchapters) return BBS_ERR_RULE;
    const char *text = book->chapters[book->chapter].text;
    if (!text) return BBS_ERR_IO;
    int pages = 0;
    if (bbs_page_slice(text, font, gap, 0, NULL, &pages) != BBS_OK) return BBS_ERR_RULE;
    int page = book->page + delta;
    int chapter = book->chapter;
    if (page >= pages) {
        if (chapter + 1 >= book->nchapters) return BBS_OK;
        chapter++;
        page = 0;
        if (!book->chapters[chapter].text) return BBS_ERR_IO;
    } else if (page < 0) {
        if (chapter == 0) {
            book->page = 0;
            return BBS_OK;
        }
        chapter--;
        if (!book->chapters[chapter].text) return BBS_ERR_IO;
        if (bbs_page_slice(book->chapters[chapter].text, font, gap, 0, NULL, &pages) != BBS_OK) return BBS_ERR_RULE;
        page = pages - 1;
    }
    book->chapter = chapter;
    book->page = page;
    return BBS_OK;
}

int bbs_book_jump(BbsBook *book, int chapter) {
    if (!book || chapter < 0 || chapter >= book->nchapters) return BBS_ERR_RULE;
    book->chapter = chapter;
    book->page = 0;
    return BBS_OK;
}

int bbs_book_mark(BbsBook *book) {
    if (!book) return BBS_ERR_RULE;
    for (int i = 0; i < book->nmarks; i++) {
        if (book->marks[i].chapter == book->chapter && book->marks[i].page == book->page) return BBS_OK;
    }
    BbsMark *g = realloc(book->marks, (size_t)(book->nmarks + 1) * sizeof(BbsMark));
    if (!g) return BBS_ERR_IO;
    book->marks = g;
    book->marks[book->nmarks].chapter = book->chapter;
    book->marks[book->nmarks].page = book->page;
    book->nmarks++;
    return BBS_OK;
}

int bbs_cache_ahead(BbsLibrary *lib, int book_index, int tier, int limit, BbsGet get, void *ctx, int *fetched, const char **err) {
    if (fetched) *fetched = 0;
    if (book_index < 0 || book_index >= lib->nbooks) return BBS_ERR_RULE;
    BbsBook *b = &lib->books[book_index];
    if (b->local_txt) return BBS_OK;
    const BbsSource *src = find_source(lib, b->source_url);
    if (!src) {
        if (err) *err = "book source is gone";
        return BBS_ERR_RULE;
    }
    if (read_over(src, tier) || (src->content_rule && bbs_rule_min_tier(src->content_rule) >= BBS_TIER_SCRIPT)) {
        if (err) *err = "content rule is not available";
        return BBS_ERR_TIER;
    }
    int got = 0;
    for (int i = b->chapter; i < b->nchapters && got < limit; i++) {
        if (b->chapters[i].text) continue;
        char *html = NULL;
        if (!get || get(b->chapters[i].url, &html, ctx) != BBS_OK || !html) {
            free(html);
            if (err) *err = "chapter fetch failed";
            return BBS_ERR_IO;
        }
        char *text = content_of(lib, src, tier, html, err);
        free(html);
        if (!text) return BBS_ERR_RULE;
        b->chapters[i].text = text;
        got++;
    }
    if (fetched) *fetched = got;
    return BBS_OK;
}

static int same_name(const char *a, const char *b) {
    return a && b && strcmp(a, b) == 0;
}

int bbs_swap_source(BbsLibrary *lib, int book_index, int tier, BbsGet get, void *ctx, const char **err) {
    if (book_index < 0 || book_index >= lib->nbooks) return BBS_ERR_RULE;
    BbsBook *b = &lib->books[book_index];
    if (b->local_txt) {
        if (err) *err = "a local text has no other source";
        return BBS_ERR_RULE;
    }
    const char *current = b->chapters && b->chapter < b->nchapters ? b->chapters[b->chapter].name : NULL;
    BbsCandidate *hits = NULL;
    int n = 0;
    int rc = bbs_search(lib, tier, b->name, get, ctx, &hits, &n, err);
    if (rc != BBS_OK) return rc;
    int pick = -1;
    for (int i = 0; i < n; i++) {
        if (!same_name(hits[i].name, b->name)) continue;
        if (b->source_url && hits[i].source_url && strcmp(hits[i].source_url, b->source_url) == 0) continue;
        if (b->author && hits[i].author && strcmp(b->author, hits[i].author) != 0) continue;
        pick = i;
        break;
    }
    if (pick < 0) {
        bbs_candidates_free(hits, n);
        if (err) *err = "no other source has this book";
        return BBS_ERR_RULE;
    }
    const BbsSource *src = find_source(lib, hits[pick].source_url);
    char *html = NULL;
    if (!src || !get || get(hits[pick].book_url, &html, ctx) != BBS_OK || !html) {
        free(html);
        bbs_candidates_free(hits, n);
        if (err) *err = "new source page fetch failed";
        return BBS_ERR_IO;
    }
    BbsChapter *chs = NULL;
    int nc = 0;
    rc = toc_from(src, tier, hits[pick].book_url, html, &chs, &nc, err);
    free(html);
    if (rc != BBS_OK) {
        bbs_candidates_free(hits, n);
        return rc;
    }
    int at = 0;
    if (current) {
        for (int i = 0; i < nc; i++) {
            if (same_name(chs[i].name, current)) {
                at = i;
                break;
            }
        }
    }
    for (int i = 0; i < b->nchapters; i++) free_chapter(&b->chapters[i]);
    free(b->chapters);
    free(b->source_url);
    free(b->book_url);
    b->source_url = dup_str(hits[pick].source_url);
    b->book_url = dup_str(hits[pick].book_url);
    b->chapters = chs;
    b->nchapters = nc;
    b->chapter = at;
    b->page = 0;
    bbs_candidates_free(hits, n);
    return BBS_OK;
}

int bbs_library_replace(BbsLibrary *lib, const char *pattern, const char *replacement) {
    if (!pattern || !pattern[0]) return BBS_ERR_RULE;
    BbsReplace *g = realloc(lib->replaces, (size_t)(lib->nreplaces + 1) * sizeof(BbsReplace));
    if (!g) return BBS_ERR_IO;
    lib->replaces = g;
    lib->replaces[lib->nreplaces].pattern = dup_str(pattern);
    lib->replaces[lib->nreplaces].replacement = dup_str(replacement ? replacement : "");
    lib->nreplaces++;
    for (int b = 0; b < lib->nbooks; b++) {
        for (int c = 0; c < lib->books[b].nchapters; c++) {
            if (!lib->books[b].chapters[c].text) continue;
            char *next = apply_one_replace(lib->books[b].chapters[c].text, pattern, replacement ? replacement : "");
            if (!next) continue;
            free(lib->books[b].chapters[c].text);
            lib->books[b].chapters[c].text = next;
        }
    }
    return BBS_OK;
}

void bbs_library_style(BbsLibrary *lib, int font, int gap, const char *paper) {
    if (font > 0) {
        if (font < 16) font = 16;
        if (font > 40) font = 40;
        lib->font = font;
    }
    if (gap >= 0) {
        if (gap > 24) gap = 24;
        lib->gap = gap;
    }
    if (paper && (strcmp(paper, "paper") == 0 || strcmp(paper, "night") == 0)) {
        free(lib->paper);
        lib->paper = dup_str(paper);
    }
}

int bbs_library_enable(BbsLibrary *lib, int index, int on) {
    if (index < 0 || index >= lib->nsources) return BBS_ERR_RULE;
    lib->sources[index].enabled = on ? 1 : 0;
    return BBS_OK;
}

static BbsSource copy_source(const BbsSource *s) {
    BbsSource d;
    memset(&d, 0, sizeof(d));
    d.enabled = s->enabled;
    d.name = dup_str(s->name);
    d.url = dup_str(s->url);
    d.group = dup_str(s->group);
    d.search_url = dup_str(s->search_url);
    d.book_list = dup_str(s->book_list);
    d.name_rule = dup_str(s->name_rule);
    d.author_rule = dup_str(s->author_rule);
    d.book_url_rule = dup_str(s->book_url_rule);
    d.cover_rule = dup_str(s->cover_rule);
    d.intro_rule = dup_str(s->intro_rule);
    d.chapter_list = dup_str(s->chapter_list);
    d.chapter_name = dup_str(s->chapter_name);
    d.chapter_url = dup_str(s->chapter_url);
    d.content_rule = dup_str(s->content_rule);
    d.explore_url = dup_str(s->explore_url);
    d.explore_list = dup_str(s->explore_list);
    d.explore_name = dup_str(s->explore_name);
    d.explore_author = dup_str(s->explore_author);
    d.explore_book_url = dup_str(s->explore_book_url);
    d.explore_cover = dup_str(s->explore_cover);
    d.explore_intro = dup_str(s->explore_intro);
    return d;
}

int bbs_library_import(BbsLibrary *lib, const char *legado_json, const char **err) {
    BbsSource *incoming = NULL;
    int n = 0;
    int rc = bbs_source_load(legado_json, &incoming, &n, err);
    if (rc != BBS_OK) return rc;
    for (int i = 0; i < n; i++) {
        int found = -1;
        if (incoming[i].url) {
            for (int j = 0; j < lib->nsources; j++) {
                if (lib->sources[j].url && strcmp(lib->sources[j].url, incoming[i].url) == 0) found = j;
            }
        }
        BbsSource copy = copy_source(&incoming[i]);
        if (found >= 0) {
            copy.enabled = lib->sources[found].enabled;
            BbsSource old = lib->sources[found];
            lib->sources[found] = copy;
            bbs_source_clear(&old);
        } else {
            BbsSource *g = realloc(lib->sources, (size_t)(lib->nsources + 1) * sizeof(BbsSource));
            if (!g) {
                bbs_source_free(incoming, n);
                return BBS_ERR_IO;
            }
            lib->sources = g;
            lib->sources[lib->nsources++] = copy;
        }
    }
    bbs_source_free(incoming, n);
    return BBS_OK;
}

static void emit_str(FILE *f, const char *s) {
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)nz(s); *p; p++) {
        if (*p == '"' || *p == '\\') {
            fputc('\\', f);
            fputc((int)*p, f);
        } else if (*p == '\n') fputs("\\n", f);
        else if (*p < 0x20) fprintf(f, "\\u%04x", *p);
        else fputc((int)*p, f);
    }
    fputc('"', f);
}

static void emit_key(FILE *f, const char *key, const char *val, int comma) {
    fputc('"', f);
    fputs(key, f);
    fputs("\":", f);
    emit_str(f, val);
    if (comma) fputc(',', f);
}

static int save_fp(const BbsLibrary *lib, FILE *f) {
    fprintf(f, "{\"font\":%d,\"gap\":%d,\"paper\":", lib->font, lib->gap);
    emit_str(f, lib->paper);
    fprintf(f, ",\"nextId\":%d,\"sources\":[", lib->next_id);
    for (int i = 0; i < lib->nsources; i++) {
        const BbsSource *s = &lib->sources[i];
        if (i) fputc(',', f);
        fprintf(f, "{\"enabled\":%s,", s->enabled ? "true" : "false");
        emit_key(f, "name", s->name, 1);
        emit_key(f, "url", s->url, 1);
        emit_key(f, "group", s->group, 1);
        emit_key(f, "searchUrl", s->search_url, 1);
        emit_key(f, "bookList", s->book_list, 1);
        emit_key(f, "nameRule", s->name_rule, 1);
        emit_key(f, "authorRule", s->author_rule, 1);
        emit_key(f, "bookUrlRule", s->book_url_rule, 1);
        emit_key(f, "coverRule", s->cover_rule, 1);
        emit_key(f, "introRule", s->intro_rule, 1);
        emit_key(f, "chapterList", s->chapter_list, 1);
        emit_key(f, "chapterName", s->chapter_name, 1);
        emit_key(f, "chapterUrl", s->chapter_url, 1);
        emit_key(f, "contentRule", s->content_rule, 1);
        emit_key(f, "exploreUrl", s->explore_url, 1);
        emit_key(f, "exploreList", s->explore_list, 1);
        emit_key(f, "exploreName", s->explore_name, 1);
        emit_key(f, "exploreAuthor", s->explore_author, 1);
        emit_key(f, "exploreBookUrl", s->explore_book_url, 1);
        emit_key(f, "exploreCover", s->explore_cover, 1);
        emit_key(f, "exploreIntro", s->explore_intro, 0);
        fputc('}', f);
    }
    fputs("],\"replaces\":[", f);
    for (int i = 0; i < lib->nreplaces; i++) {
        if (i) fputc(',', f);
        fputc('{', f);
        emit_key(f, "pattern", lib->replaces[i].pattern, 1);
        emit_key(f, "replacement", lib->replaces[i].replacement, 0);
        fputc('}', f);
    }
    fputs("],\"books\":[", f);
    for (int i = 0; i < lib->nbooks; i++) {
        const BbsBook *b = &lib->books[i];
        if (i) fputc(',', f);
        fprintf(f, "{\"id\":%d,\"local\":%s,\"chapter\":%d,\"page\":%d,", b->id, b->local_txt ? "true" : "false", b->chapter, b->page);
        emit_key(f, "name", b->name, 1);
        emit_key(f, "author", b->author, 1);
        emit_key(f, "cover", b->cover, 1);
        emit_key(f, "intro", b->intro, 1);
        emit_key(f, "sourceUrl", b->source_url, 1);
        emit_key(f, "bookUrl", b->book_url, 1);
        fputs("\"chapters\":[", f);
        for (int c = 0; c < b->nchapters; c++) {
            if (c) fputc(',', f);
            fputc('{', f);
            emit_key(f, "name", b->chapters[c].name, 1);
            emit_key(f, "url", b->chapters[c].url, 1);
            if (b->chapters[c].text) emit_key(f, "text", b->chapters[c].text, 0);
            else fputs("\"text\":null", f);
            fputc('}', f);
        }
        fputs("],\"marks\":[", f);
        for (int m = 0; m < b->nmarks; m++) {
            if (m) fputc(',', f);
            fprintf(f, "{\"chapter\":%d,\"page\":%d}", b->marks[m].chapter, b->marks[m].page);
        }
        fputs("]}", f);
    }
    fputs("]}", f);
    return ferror(f) ? BBS_ERR_IO : BBS_OK;
}

int bbs_library_save(const BbsLibrary *lib, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return BBS_ERR_IO;
    int rc = save_fp(lib, f);
    fclose(f);
    return rc;
}

static char *jstr(const BbsJson *obj, const char *key) {
    const char *s = bbs_json_str(bbs_json_get(obj, key));
    return s ? dup_str(s) : NULL;
}

static int jbool(const BbsJson *obj, const char *key, int fallback) {
    const BbsJson *j = bbs_json_get(obj, key);
    if (!j || j->type != BBS_JSON_BOOL) return fallback;
    return j->b ? 1 : 0;
}

static int jint(const BbsJson *obj, const char *key, int fallback) {
    const BbsJson *j = bbs_json_get(obj, key);
    if (!j || j->type != BBS_JSON_NUM) return fallback;
    return (int)j->num;
}

static BbsSource source_from_norm(const BbsJson *o) {
    BbsSource s;
    memset(&s, 0, sizeof(s));
    s.enabled = jbool(o, "enabled", 1);
    s.name = jstr(o, "name");
    s.url = jstr(o, "url");
    s.group = jstr(o, "group");
    s.search_url = jstr(o, "searchUrl");
    s.book_list = jstr(o, "bookList");
    s.name_rule = jstr(o, "nameRule");
    s.author_rule = jstr(o, "authorRule");
    s.book_url_rule = jstr(o, "bookUrlRule");
    s.cover_rule = jstr(o, "coverRule");
    s.intro_rule = jstr(o, "introRule");
    s.chapter_list = jstr(o, "chapterList");
    s.chapter_name = jstr(o, "chapterName");
    s.chapter_url = jstr(o, "chapterUrl");
    s.content_rule = jstr(o, "contentRule");
    s.explore_url = jstr(o, "exploreUrl");
    s.explore_list = jstr(o, "exploreList");
    s.explore_name = jstr(o, "exploreName");
    s.explore_author = jstr(o, "exploreAuthor");
    s.explore_book_url = jstr(o, "exploreBookUrl");
    s.explore_cover = jstr(o, "exploreCover");
    s.explore_intro = jstr(o, "exploreIntro");
    return s;
}

int bbs_library_load(BbsLibrary *lib, const char *path, const char **err) {
    bbs_library_free(lib);
    bbs_library_init(lib);
    char *text = bbs_read_file(path, err);
    if (!text) return BBS_ERR_IO;
    const char *perr = "";
    BbsJson *root = bbs_json_parse(text, &perr);
    free(text);
    if (!root || root->type != BBS_JSON_OBJ) {
        bbs_json_free(root);
        if (err) *err = "library file is not an object";
        return BBS_ERR_PARSE;
    }
    lib->font = jint(root, "font", 22);
    lib->gap = jint(root, "gap", 8);
    free(lib->paper);
    lib->paper = jstr(root, "paper");
    if (!lib->paper) lib->paper = dup_str("paper");
    lib->next_id = jint(root, "nextId", 1);
    const BbsJson *sources = bbs_json_get(root, "sources");
    if (sources && sources->type == BBS_JSON_ARR) {
        lib->sources = calloc((size_t)(sources->narr > 0 ? sources->narr : 1), sizeof(BbsSource));
        lib->nsources = sources->narr;
        for (int i = 0; i < sources->narr; i++) lib->sources[i] = source_from_norm(sources->arr[i]);
    }
    const BbsJson *repl = bbs_json_get(root, "replaces");
    if (repl && repl->type == BBS_JSON_ARR) {
        lib->replaces = calloc((size_t)(repl->narr > 0 ? repl->narr : 1), sizeof(BbsReplace));
        lib->nreplaces = repl->narr;
        for (int i = 0; i < repl->narr; i++) {
            lib->replaces[i].pattern = jstr(repl->arr[i], "pattern");
            lib->replaces[i].replacement = jstr(repl->arr[i], "replacement");
        }
    }
    const BbsJson *books = bbs_json_get(root, "books");
    if (books && books->type == BBS_JSON_ARR) {
        lib->books = calloc((size_t)(books->narr > 0 ? books->narr : 1), sizeof(BbsBook));
        lib->nbooks = books->narr;
        for (int i = 0; i < books->narr; i++) {
            const BbsJson *o = books->arr[i];
            BbsBook *b = &lib->books[i];
            memset(b, 0, sizeof(*b));
            b->id = jint(o, "id", i + 1);
            b->local_txt = jbool(o, "local", 0);
            b->chapter = jint(o, "chapter", 0);
            b->page = jint(o, "page", 0);
            b->name = jstr(o, "name");
            b->author = jstr(o, "author");
            b->cover = jstr(o, "cover");
            b->intro = jstr(o, "intro");
            b->source_url = jstr(o, "sourceUrl");
            b->book_url = jstr(o, "bookUrl");
            const BbsJson *chs = bbs_json_get(o, "chapters");
            if (chs && chs->type == BBS_JSON_ARR) {
                b->chapters = calloc((size_t)(chs->narr > 0 ? chs->narr : 1), sizeof(BbsChapter));
                b->nchapters = chs->narr;
                for (int c = 0; c < chs->narr; c++) {
                    b->chapters[c].name = jstr(chs->arr[c], "name");
                    b->chapters[c].url = jstr(chs->arr[c], "url");
                    const BbsJson *body = bbs_json_get(chs->arr[c], "text");
                    if (body && body->type == BBS_JSON_STR) b->chapters[c].text = dup_str(body->str ? body->str : "");
                }
            }
            const BbsJson *marks = bbs_json_get(o, "marks");
            if (marks && marks->type == BBS_JSON_ARR) {
                b->marks = calloc((size_t)(marks->narr > 0 ? marks->narr : 1), sizeof(BbsMark));
                b->nmarks = marks->narr;
                for (int m = 0; m < marks->narr; m++) {
                    b->marks[m].chapter = jint(marks->arr[m], "chapter", 0);
                    b->marks[m].page = jint(marks->arr[m], "page", 0);
                }
            }
        }
    }
    bbs_json_free(root);
    return BBS_OK;
}

int bbs_candidates_write(const char *path, const BbsCandidate *hits, int count) {
    FILE *f = fopen(path, "wb");
    if (!f) return BBS_ERR_IO;
    fputc('[', f);
    for (int i = 0; i < count; i++) {
        if (i) fputc(',', f);
        fputc('{', f);
        emit_key(f, "name", hits[i].name, 1);
        emit_key(f, "author", hits[i].author, 1);
        emit_key(f, "bookUrl", hits[i].book_url, 1);
        emit_key(f, "cover", hits[i].cover, 1);
        emit_key(f, "intro", hits[i].intro, 1);
        emit_key(f, "sourceUrl", hits[i].source_url, 1);
        emit_key(f, "sourceName", hits[i].source_name, 0);
        fputc('}', f);
    }
    fputc(']', f);
    fclose(f);
    return BBS_OK;
}

int bbs_candidates_read(const char *path, BbsCandidate **hits, int *count, const char **err) {
    if (hits) *hits = NULL;
    if (count) *count = 0;
    char *text = bbs_read_file(path, err);
    if (!text) return BBS_ERR_IO;
    const char *perr = "";
    BbsJson *root = bbs_json_parse(text, &perr);
    free(text);
    if (!root || root->type != BBS_JSON_ARR) {
        bbs_json_free(root);
        if (err) *err = "hits file is not an array";
        return BBS_ERR_PARSE;
    }
    BbsCandidate *list = calloc((size_t)(root->narr > 0 ? root->narr : 1), sizeof(BbsCandidate));
    for (int i = 0; i < root->narr; i++) {
        list[i].name = jstr(root->arr[i], "name");
        list[i].author = jstr(root->arr[i], "author");
        list[i].book_url = jstr(root->arr[i], "bookUrl");
        list[i].cover = jstr(root->arr[i], "cover");
        list[i].intro = jstr(root->arr[i], "intro");
        list[i].source_url = jstr(root->arr[i], "sourceUrl");
        list[i].source_name = jstr(root->arr[i], "sourceName");
    }
    if (count) *count = root->narr;
    if (hits) *hits = list;
    else bbs_candidates_free(list, root->narr);
    bbs_json_free(root);
    return BBS_OK;
}

int bbs_http_get(const char *url, char **body, void *ctx) {
    (void)ctx;
    if (body) *body = NULL;
    if (!url || (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0)) return BBS_ERR_RULE;
    int fds[2];
    if (pipe(fds) != 0) return BBS_ERR_IO;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return BBS_ERR_IO;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        execlp("curl", "curl", "-fsSL", "--max-time", "20", url, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    size_t cap = 4096;
    size_t n = 0;
    char *buf = malloc(cap);
    if (!buf) {
        close(fds[0]);
        waitpid(pid, NULL, 0);
        return BBS_ERR_IO;
    }
    for (;;) {
        if (n + 2048 > cap) {
            if (cap >= 2 * 1024 * 1024) break;
            cap *= 2;
            char *g = realloc(buf, cap);
            if (!g) {
                free(buf);
                close(fds[0]);
                waitpid(pid, NULL, 0);
                return BBS_ERR_IO;
            }
            buf = g;
        }
        ssize_t got = read(fds[0], buf + n, cap - n - 1);
        if (got < 0) {
            free(buf);
            close(fds[0]);
            waitpid(pid, NULL, 0);
            return BBS_ERR_IO;
        }
        if (got == 0) break;
        n += (size_t)got;
    }
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    buf[n] = 0;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        free(buf);
        return BBS_ERR_IO;
    }
    if (body) *body = buf;
    else free(buf);
    return BBS_OK;
}
