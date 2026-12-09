#include "bbs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n + 1);
    return d;
}

static char *field(const BbsJson *obj, const char *key) {
    const char *s = bbs_json_str(bbs_json_get(obj, key));
    return s ? dup_str(s) : NULL;
}

static char *rule_field(const BbsJson *obj, const char *group, const char *key) {
    const BbsJson *g = bbs_json_get(obj, group);
    if (!g) return NULL;
    return field(g, key);
}

static void load_one(const BbsJson *obj, BbsSource *s) {
    memset(s, 0, sizeof(*s));
    s->enabled = 1;
    const BbsJson *en = bbs_json_get(obj, "enabled");
    if (en && en->type == BBS_JSON_BOOL) s->enabled = en->b ? 1 : 0;
    s->name = field(obj, "bookSourceName");
    s->url = field(obj, "bookSourceUrl");
    s->group = field(obj, "bookSourceGroup");
    s->search_url = field(obj, "searchUrl");
    s->book_list = rule_field(obj, "ruleSearch", "bookList");
    s->name_rule = rule_field(obj, "ruleSearch", "name");
    s->author_rule = rule_field(obj, "ruleSearch", "author");
    s->book_url_rule = rule_field(obj, "ruleSearch", "bookUrl");
    s->cover_rule = rule_field(obj, "ruleSearch", "coverUrl");
    s->intro_rule = rule_field(obj, "ruleSearch", "intro");
    s->chapter_list = rule_field(obj, "ruleToc", "chapterList");
    s->chapter_name = rule_field(obj, "ruleToc", "chapterName");
    s->chapter_url = rule_field(obj, "ruleToc", "chapterUrl");
    s->content_rule = rule_field(obj, "ruleContent", "content");
    s->explore_url = field(obj, "exploreUrl");
    s->explore_list = rule_field(obj, "ruleExplore", "bookList");
    s->explore_name = rule_field(obj, "ruleExplore", "name");
    s->explore_author = rule_field(obj, "ruleExplore", "author");
    s->explore_book_url = rule_field(obj, "ruleExplore", "bookUrl");
    s->explore_cover = rule_field(obj, "ruleExplore", "coverUrl");
    s->explore_intro = rule_field(obj, "ruleExplore", "intro");
}

int bbs_source_load(const char *json_text, BbsSource **out, int *count, const char **err) {
    if (out) *out = NULL;
    if (count) *count = 0;
    const char *local = "";
    BbsJson *root = bbs_json_parse(json_text, &local);
    if (!root) {
        if (err) *err = local;
        return BBS_ERR_PARSE;
    }
    const BbsJson *items[128];
    int n = 0;
    if (root->type == BBS_JSON_ARR) {
        n = root->narr;
        if (n < 0) n = 0;
        if (n > 128) n = 128;
        for (int i = 0; i < n; i++) items[i] = root->arr[i];
    } else if (root->type == BBS_JSON_OBJ) {
        items[0] = root;
        n = 1;
    } else {
        bbs_json_free(root);
        if (err) *err = "book source JSON must be an object or an array";
        return BBS_ERR_PARSE;
    }
    BbsSource *list = calloc((size_t)n, sizeof(BbsSource));
    if (!list && n > 0) {
        bbs_json_free(root);
        if (err) *err = "out of memory";
        return BBS_ERR_IO;
    }
    for (int i = 0; i < n; i++) load_one(items[i], &list[i]);
    bbs_json_free(root);
    if (out) *out = list;
    if (count) *count = n;
    return BBS_OK;
}

static void free_source(BbsSource *s) {
    free(s->name);
    free(s->url);
    free(s->group);
    free(s->search_url);
    free(s->book_list);
    free(s->name_rule);
    free(s->author_rule);
    free(s->book_url_rule);
    free(s->cover_rule);
    free(s->intro_rule);
    free(s->chapter_list);
    free(s->chapter_name);
    free(s->chapter_url);
    free(s->content_rule);
    free(s->explore_url);
    free(s->explore_list);
    free(s->explore_name);
    free(s->explore_author);
    free(s->explore_book_url);
    free(s->explore_cover);
    free(s->explore_intro);
}

void bbs_source_clear(BbsSource *source) {
    if (!source) return;
    free_source(source);
    memset(source, 0, sizeof(*source));
}

void bbs_source_free(BbsSource *sources, int count) {
    if (!sources) return;
    for (int i = 0; i < count; i++) free_source(&sources[i]);
    free(sources);
}

static int rule_over(const char *rule, int tier) {
    if (!rule) return 0;
    return bbs_rule_min_tier(rule) > tier;
}

int bbs_source_blocked(const BbsSource *src, int tier) {
    const char *rules[] = {
        src->search_url, src->book_list, src->name_rule, src->author_rule, src->book_url_rule,
        src->cover_rule, src->intro_rule, src->chapter_list, src->chapter_name, src->chapter_url,
        src->content_rule};
    for (size_t i = 0; i < sizeof(rules) / sizeof(rules[0]); i++) {
        if (rule_over(rules[i], tier)) return 1;
    }
    return 0;
}

char *bbs_read_file(const char *path, const char **err) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (err) *err = "cannot open file";
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        if (err) *err = "cannot read file";
        return NULL;
    }
    long n = ftell(f);
    if (n < 0) {
        fclose(f);
        if (err) *err = "cannot read file";
        return NULL;
    }
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) {
        fclose(f);
        if (err) *err = "out of memory";
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    return buf;
}

int bbs_write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (!f) return BBS_ERR_IO;
    size_t n = strlen(text ? text : "");
    size_t w = fwrite(text ? text : "", 1, n, f);
    fclose(f);
    return w == n ? BBS_OK : BBS_ERR_IO;
}

const char *bbs_err_name(int code) {
    switch (code) {
        case BBS_OK: return "ok";
        case BBS_ERR_PARSE: return "parse";
        case BBS_ERR_TIER: return "tier";
        case BBS_ERR_RULE: return "rule";
        case BBS_ERR_ENGINE: return "engine";
        case BBS_ERR_IO: return "io";
        default: return "error";
    }
}
