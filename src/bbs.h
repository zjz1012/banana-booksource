#ifndef BBS_H
#define BBS_H

#include <stddef.h>

enum {
    BBS_OK = 0,
    BBS_ERR_PARSE = 1,
    BBS_ERR_TIER = 2,
    BBS_ERR_RULE = 3,
    BBS_ERR_ENGINE = 4,
    BBS_ERR_IO = 5
};

enum {
    BBS_BOARD_UNKNOWN = 0,
    BBS_BOARD_RGDS = 1,
    BBS_BOARD_PLUS = 2
};

enum {
    BBS_TIER_STATIC = 1,
    BBS_TIER_SCRIPT = 2,
    BBS_TIER_WEBVIEW = 3
};

typedef struct BbsTier {
    int board;
    long mem_kb;
    int tier;
    const char *reason;
} BbsTier;

void bbs_tier_resolve(const char *model, const char *compatible, long mem_kb,
                      const char *force, BbsTier *out);
int bbs_tier_from_system(BbsTier *out);

typedef enum {
    BBS_JSON_NULL,
    BBS_JSON_BOOL,
    BBS_JSON_NUM,
    BBS_JSON_STR,
    BBS_JSON_ARR,
    BBS_JSON_OBJ
} BbsJsonType;

typedef struct BbsJson BbsJson;
struct BbsJson {
    BbsJsonType type;
    char *str;
    double num;
    int b;
    BbsJson **arr;
    int narr;
    char **keys;
    BbsJson **vals;
    int nobj;
};

BbsJson *bbs_json_parse(const char *text, const char **err);
void bbs_json_free(BbsJson *j);
const BbsJson *bbs_json_get(const BbsJson *obj, const char *key);
const char *bbs_json_str(const BbsJson *j);

typedef struct BbsNode BbsNode;
struct BbsNode {
    char *tag;
    char *id;
    char *cls;
    char *text;
    char **attr_k;
    char **attr_v;
    int nattr;
    BbsNode **kids;
    int nkids;
    BbsNode *parent;
};

BbsNode *bbs_html_parse(const char *html);
void bbs_html_free(BbsNode *root);
const char *bbs_node_attr(const BbsNode *n, const char *key);
char *bbs_html_emit(const BbsNode *n);

typedef struct BbsSource {
    char *name;
    char *url;
    char *group;
    char *search_url;
    char *book_list;
    char *name_rule;
    char *author_rule;
    char *book_url_rule;
    char *cover_rule;
    char *intro_rule;
    char *chapter_list;
    char *chapter_name;
    char *chapter_url;
    char *content_rule;
} BbsSource;

int bbs_source_load(const char *json_text, BbsSource **out, int *count, const char **err);
void bbs_source_free(BbsSource *sources, int count);
int bbs_rule_min_tier(const char *rule);
int bbs_source_blocked(const BbsSource *src, int tier);

int bbs_rule_apply(const char *rule, const char *doc, int tier, char **out, const char **err);
int bbs_rule_list(const char *list_rule, const char *html, int tier,
                  char ***items_html, int *count, const char **err);

char *bbs_read_file(const char *path, const char **err);
int bbs_write_file(const char *path, const char *text);

const char *bbs_err_name(int code);

#endif
