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
    int enabled;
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
    char *explore_url;
    char *explore_list;
    char *explore_name;
    char *explore_author;
    char *explore_book_url;
    char *explore_cover;
    char *explore_intro;
} BbsSource;

int bbs_source_load(const char *json_text, BbsSource **out, int *count, const char **err);
void bbs_source_free(BbsSource *sources, int count);
void bbs_source_clear(BbsSource *source);
int bbs_rule_min_tier(const char *rule);
int bbs_source_blocked(const BbsSource *src, int tier);

int bbs_rule_apply(const char *rule, const char *doc, int tier, char **out, const char **err);
int bbs_rule_list(const char *list_rule, const char *html, int tier,
                  char ***items_html, int *count, const char **err);

char *bbs_read_file(const char *path, const char **err);
int bbs_write_file(const char *path, const char *text);

const char *bbs_err_name(int code);

typedef int (*BbsGet)(const char *url, char **body, void *ctx);

typedef struct BbsCandidate {
    char *name;
    char *author;
    char *book_url;
    char *cover;
    char *intro;
    char *source_url;
    char *source_name;
} BbsCandidate;

typedef struct BbsChapter {
    char *name;
    char *url;
    char *text;
} BbsChapter;

typedef struct BbsMark {
    int chapter;
    int page;
} BbsMark;

typedef struct BbsReplace {
    char *pattern;
    char *replacement;
} BbsReplace;

typedef struct BbsBook {
    int id;
    int local_txt;
    char *name;
    char *author;
    char *cover;
    char *intro;
    char *source_url;
    char *book_url;
    int chapter;
    int page;
    BbsChapter *chapters;
    int nchapters;
    BbsMark *marks;
    int nmarks;
} BbsBook;

typedef struct BbsLibrary {
    int font;
    int gap;
    char *paper;
    int next_id;
    BbsSource *sources;
    int nsources;
    BbsBook *books;
    int nbooks;
    BbsReplace *replaces;
    int nreplaces;
} BbsLibrary;

void bbs_library_init(BbsLibrary *lib);
void bbs_library_free(BbsLibrary *lib);
int bbs_library_import(BbsLibrary *lib, const char *legado_json, const char **err);
int bbs_library_save(const BbsLibrary *lib, const char *path);
int bbs_library_load(BbsLibrary *lib, const char *path, const char **err);
int bbs_library_enable(BbsLibrary *lib, int index, int on);

int bbs_search_url(const BbsSource *src, const char *key, char **url, const char **err);
int bbs_abs_url(const char *base, const char *ref, char **out);
int bbs_search(const BbsLibrary *lib, int tier, const char *key, BbsGet get, void *ctx,
               BbsCandidate **out, int *count, const char **err);
int bbs_explore(const BbsLibrary *lib, int source_index, int tier, BbsGet get, void *ctx,
                BbsCandidate **out, int *count, const char **err);
void bbs_candidates_free(BbsCandidate *hits, int count);
int bbs_candidates_write(const char *path, const BbsCandidate *hits, int count);
int bbs_candidates_read(const char *path, BbsCandidate **hits, int *count, const char **err);

int bbs_library_add(BbsLibrary *lib, const BbsCandidate *hit, int tier, BbsGet get, void *ctx, const char **err);
int bbs_library_add_txt(BbsLibrary *lib, const char *path, const char **err);
int bbs_book_turn(BbsBook *book, int font, int gap, int delta);
int bbs_book_jump(BbsBook *book, int chapter);
int bbs_book_mark(BbsBook *book);
int bbs_page_slice(const char *text, int font, int gap, int page, char **out, int *npages);
int bbs_cache_ahead(BbsLibrary *lib, int book_index, int tier, int limit, BbsGet get, void *ctx, int *fetched, const char **err);
int bbs_swap_source(BbsLibrary *lib, int book_index, int tier, BbsGet get, void *ctx, const char **err);
int bbs_library_replace(BbsLibrary *lib, const char *pattern, const char *replacement);
void bbs_library_style(BbsLibrary *lib, int font, int gap, const char *paper);

int bbs_http_get(const char *url, char **body, void *ctx);
int bbs_cli_library(int argc, char **argv);

enum {
    BBS_DRAFT_NAME = 0,
    BBS_DRAFT_URL = 1,
    BBS_DRAFT_SEARCH = 2,
    BBS_DRAFT_LIST = 3,
    BBS_DRAFT_NAME_RULE = 4,
    BBS_DRAFT_CONTENT = 5,
    BBS_DRAFT_FIELDS = 6
};

typedef struct BbsIme {
    char *blob;
    char **abbr;
    char **spell;
    char **text;
    int *freq;
    int count;
    char *path;
} BbsIme;

typedef struct BbsDraft {
    char field[BBS_DRAFT_FIELDS][384];
    int at;
    int pinyin;
    char spell[16];
} BbsDraft;

int bbs_ime_open(BbsIme *ime, const char *path);
void bbs_ime_close(BbsIme *ime);
int bbs_ime_query(const BbsIme *ime, const char *spell, char **out, int cap);
const char *bbs_draft_label(int field);
void bbs_draft_init(BbsDraft *draft, int pinyin);
void bbs_draft_type(BbsDraft *draft, const char *text);
void bbs_draft_backspace(BbsDraft *draft);
int bbs_draft_pick(BbsDraft *draft, const BbsIme *ime, int index);
void bbs_draft_space(BbsDraft *draft, const BbsIme *ime);
void bbs_draft_move(BbsDraft *draft, int delta);
void bbs_draft_pinyin(BbsDraft *draft, int on);
int bbs_draft_commit(BbsLibrary *lib, const BbsDraft *draft, const char **err);

#endif
