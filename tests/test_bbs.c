#include "../src/bbs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed = 0;

static void expect(int cond, const char *msg) {
    if (cond) {
        printf("ok  %s\n", msg);
        return;
    }
    printf("FAIL %s\n", msg);
    failed++;
}

static void test_tier(void) {
    BbsTier t;
    bbs_tier_resolve("Anbernic RG DS Plus", "anbernic,rg-ds-plus", 1048576, NULL, &t);
    expect(t.board == BBS_BOARD_PLUS && t.tier == BBS_TIER_STATIC, "plus stays on static");
    bbs_tier_resolve("Anbernic RG DS", "anbernic,rg-ds", 3145728, NULL, &t);
    expect(t.board == BBS_BOARD_RGDS && t.tier == BBS_TIER_WEBVIEW, "rgds 3gb opens webview tier");
    bbs_tier_resolve("Anbernic RG DS", "anbernic,rg-ds", 900000, NULL, &t);
    expect(t.tier == BBS_TIER_STATIC, "low memory caps rgds to static");
    bbs_tier_resolve("Anbernic RG DS Plus", NULL, 3145728, "webview", &t);
    expect(t.tier == BBS_TIER_WEBVIEW, "BBS_TIER override wins");
}

static void test_rules(void) {
    const char *html =
        "<div class=\"book-item\">"
        "<h3><a href=\"/book/1\">三体</a></h3>"
        "<span class=\"author\">刘慈欣</span>"
        "</div>"
        "<div class=\"book-item\">"
        "<h3><a href=\"/book/2\">球状闪电</a></h3>"
        "<span class=\"author\">刘慈欣</span>"
        "</div>";
    const char *err = NULL;
    char *out = NULL;
    int rc = bbs_rule_apply(".author@text##刘##", html, BBS_TIER_STATIC, &out, &err);
    expect(rc == BBS_OK, "static css rule runs");
    expect(out && strstr(out, "慈欣") != NULL, "css text and replace");
    free(out);

    rc = bbs_rule_apply("#content@html@js:java.ajax('x')", html, BBS_TIER_STATIC, &out, &err);
    expect(rc == BBS_ERR_TIER, "plus blocks script rules");
    rc = bbs_rule_apply("https://ex.example/{{key}},{\"webView\":true}", html, BBS_TIER_STATIC, &out, &err);
    expect(rc == BBS_ERR_TIER, "plus blocks webview rules");
    rc = bbs_rule_apply("<js>java.ajax('x')</js>", html, BBS_TIER_WEBVIEW, &out, &err);
    expect(rc == BBS_ERR_ENGINE, "rgds accepts script tier but engine is not linked");

    char **items = NULL;
    int n = 0;
    rc = bbs_rule_list(".book-item", html, BBS_TIER_STATIC, &items, &n, &err);
    expect(rc == BBS_OK && n == 2, "book list finds two items");
    if (n == 2) {
        rc = bbs_rule_apply("h3 a@text", items[0], BBS_TIER_STATIC, &out, &err);
        expect(rc == BBS_OK && out && strcmp(out, "三体") == 0, "relative name rule");
        free(out);
        out = NULL;
        rc = bbs_rule_apply("h3 a@href", items[1], BBS_TIER_STATIC, &out, &err);
        expect(rc == BBS_OK && out && strcmp(out, "/book/2") == 0, "relative href rule");
        free(out);
    }
    for (int i = 0; i < n; i++) free(items[i]);
    free(items);

    const char *json = "{\"data\":{\"books\":[{\"name\":\"三体\"}]}}";
    rc = bbs_rule_apply("$.data.books[0].name", json, BBS_TIER_STATIC, &out, &err);
    expect(rc == BBS_OK && out && strcmp(out, "三体") == 0, "jsonpath name");
    free(out);
}

static void test_import(void) {
    const char *text =
        "[{\"bookSourceName\":\"示例\",\"bookSourceUrl\":\"https://ex.example\","
        "\"searchUrl\":\"/search?q={{key}}\","
        "\"ruleSearch\":{\"bookList\":\".book-item\",\"name\":\"h3 a@text\"},"
        "\"ruleContent\":{\"content\":\"#content@text\"}}]";
    const char *err = NULL;
    BbsSource *sources = NULL;
    int n = 0;
    int rc = bbs_source_load(text, &sources, &n, &err);
    expect(rc == BBS_OK && n == 1, "import one source");
    expect(sources && sources[0].name && strcmp(sources[0].name, "示例") == 0, "source name");
    expect(sources && !bbs_source_blocked(&sources[0], BBS_TIER_STATIC), "static source is allowed");
    bbs_source_free(sources, n);

    const char *js =
        "{\"bookSourceName\":\"脚本\",\"bookSourceUrl\":\"https://ex.example\","
        "\"ruleContent\":{\"content\":\"<js>result</js>\"}}";
    rc = bbs_source_load(js, &sources, &n, &err);
    expect(rc == BBS_OK && bbs_source_blocked(&sources[0], BBS_TIER_STATIC), "script source blocked on plus");
    expect(!bbs_source_blocked(&sources[0], BBS_TIER_WEBVIEW), "script source allowed on rgds tier");
    bbs_source_free(sources, n);
}

typedef struct {
    const char *url;
    const char *body;
} Fixture;

static Fixture gfix[16];
static int gnfix;

static int fake_get(const char *url, char **body, void *ctx) {
    (void)ctx;
    for (int i = 0; i < gnfix; i++) {
        if (strcmp(gfix[i].url, url) == 0) {
            *body = malloc(strlen(gfix[i].body) + 1);
            if (!*body) return BBS_ERR_IO;
            memcpy(*body, gfix[i].body, strlen(gfix[i].body) + 1);
            return BBS_OK;
        }
    }
    return BBS_ERR_IO;
}

static void put_fix(const char *url, const char *body) {
    gfix[gnfix].url = url;
    gfix[gnfix].body = body;
    gnfix++;
}

static void test_library(void) {
    const char *src =
        "["
        "{\"bookSourceName\":\"甲\",\"bookSourceUrl\":\"https://a.example\",\"searchUrl\":\"/search?q={{key}}\","
        "\"exploreUrl\":\"/explore\","
        "\"ruleSearch\":{\"bookList\":\".book-item\",\"name\":\"h3 a@text\",\"author\":\".author@text\",\"bookUrl\":\"h3 a@href\"},"
        "\"ruleToc\":{\"chapterList\":\".chapter\",\"chapterName\":\"a@text\",\"chapterUrl\":\"a@href\"},"
        "\"ruleContent\":{\"content\":\"#content@text\"},"
        "\"ruleExplore\":{\"bookList\":\".book-item\",\"name\":\"h3 a@text\",\"author\":\".author@text\",\"bookUrl\":\"h3 a@href\"}},"
        "{\"bookSourceName\":\"乙\",\"bookSourceUrl\":\"https://b.example\",\"searchUrl\":\"/search?q={{key}}\","
        "\"ruleSearch\":{\"bookList\":\".book-item\",\"name\":\"h3 a@text\",\"author\":\".author@text\",\"bookUrl\":\"h3 a@href\"},"
        "\"ruleToc\":{\"chapterList\":\".chapter\",\"chapterName\":\"a@text\",\"chapterUrl\":\"a@href\"},"
        "\"ruleContent\":{\"content\":\"#content@text\"}},"
        "{\"bookSourceName\":\"脚本\",\"bookSourceUrl\":\"https://js.example\",\"enabled\":true,"
        "\"searchUrl\":\"<js>key</js>\",\"ruleContent\":{\"content\":\"<js>x</js>\"}}"
        "]";
    const char *err = NULL;
    BbsLibrary lib;
    bbs_library_init(&lib);
    int rc = bbs_library_import(&lib, src, &err);
    expect(rc == BBS_OK && lib.nsources == 3, "import three sources into the shelf file");
    expect(lib.sources[2].enabled == 1, "legado enabled flag is kept");
    rc = bbs_search(&lib, BBS_TIER_STATIC, "三体", fake_get, NULL, NULL, NULL, &err);
    expect(rc == BBS_ERR_TIER, "script-only search is refused on the static tier");
    bbs_library_enable(&lib, 2, 0);

    char *search_a = NULL;
    char *search_b = NULL;
    bbs_search_url(&lib.sources[0], "三体", &search_a, &err);
    bbs_search_url(&lib.sources[1], "三体", &search_b, &err);
    const char *list = "<div class=\"book-item\"><h3><a href=\"/book/1\">三体</a></h3><span class=\"author\">刘慈欣</span></div>";
    const char *list_b = "<div class=\"book-item\"><h3><a href=\"/book/9\">三体</a></h3><span class=\"author\">刘慈欣</span></div>";
    const char *toc = "<div class=\"chapter\"><a href=\"/c/1\">第一章</a></div><div class=\"chapter\"><a href=\"/c/2\">第二章</a></div>";
    const char *body = "<div id=\"content\">红岸基地的黄昏广告</div>";
    gnfix = 0;
    put_fix(search_a, list);
    put_fix(search_b, list_b);
    put_fix("https://a.example/book/1", toc);
    put_fix("https://b.example/book/9", toc);
    put_fix("https://a.example/c/1", body);
    put_fix("https://a.example/c/2", body);
    put_fix("https://a.example/explore", list);

    BbsCandidate *hits = NULL;
    int n = 0;
    rc = bbs_search(&lib, BBS_TIER_STATIC, "三体", fake_get, NULL, &hits, &n, &err);
    expect(rc == BBS_OK && n == 2, "search keeps both static sources");
    expect(hits && strcmp(hits[0].name, "三体") == 0 && strcmp(hits[0].author, "刘慈欣") == 0, "search reads name and author");
    expect(hits && strcmp(hits[0].book_url, "https://a.example/book/1") == 0, "book url is absolute");

    rc = bbs_library_replace(&lib, "广告", "");
    expect(rc == BBS_OK, "add a purify rule");
    rc = bbs_library_add(&lib, &hits[0], BBS_TIER_STATIC, fake_get, NULL, &err);
    expect(rc == BBS_OK && lib.nbooks == 1 && lib.books[0].nchapters == 2, "adding a hit stores the toc");
    int fetched = 0;
    rc = bbs_cache_ahead(&lib, 0, BBS_TIER_STATIC, 2, fake_get, NULL, &fetched, &err);
    expect(rc == BBS_OK && fetched == 2, "cache the open chapter and the next one");
    expect(lib.books[0].chapters[0].text && strcmp(lib.books[0].chapters[0].text, "红岸基地的黄昏") == 0, "purify strips the ad");

    char longtext[400];
    size_t used = 0;
    for (int i = 0; i < 100; i++) {
        memcpy(longtext + used, "字", 3);
        used += 3;
    }
    longtext[used] = 0;
    char *page = NULL;
    int pages = 0;
    rc = bbs_page_slice(longtext, 40, 24, 0, &page, &pages);
    expect(rc == BBS_OK && pages == 2 && page && strlen(page) == 84 * 3, "large type splits a chapter into pages");
    free(page);
    bbs_library_style(&lib, 99, 30, "night");
    expect(lib.font == 40 && lib.gap == 24 && strcmp(lib.paper, "night") == 0, "style stays inside the screen limits");

    expect(bbs_book_mark(&lib.books[0]) == BBS_OK && lib.books[0].nmarks == 1, "bookmark the current page");
    expect(bbs_book_jump(&lib.books[0], 1) == BBS_OK && lib.books[0].chapter == 1, "jump to the second chapter");
    rc = bbs_swap_source(&lib, 0, BBS_TIER_STATIC, fake_get, NULL, &err);
    expect(rc == BBS_OK && strstr(lib.books[0].source_url, "b.example") != NULL, "swap moves the book to the other source");
    expect(lib.books[0].chapter == 1 && strcmp(lib.books[0].chapters[1].name, "第二章") == 0, "swap keeps the chapter name");

    BbsCandidate *found = NULL;
    int en = 0;
    rc = bbs_explore(&lib, 0, BBS_TIER_STATIC, fake_get, NULL, &found, &en, &err);
    expect(rc == BBS_OK && en == 1 && strcmp(found[0].name, "三体") == 0, "explore uses the static discover rule");
    bbs_candidates_free(found, en);

    expect(bbs_write_file("build/sample.txt", "第一章\n红岸\n第二章\n黑暗森林\n") == BBS_OK, "write a local text");
    rc = bbs_library_add_txt(&lib, "build/sample.txt", &err);
    expect(rc == BBS_OK && lib.books[1].nchapters == 2 && strcmp(lib.books[1].chapters[1].text, "黑暗森林") == 0, "local text splits on chapter titles");
    expect(bbs_swap_source(&lib, 1, BBS_TIER_STATIC, fake_get, NULL, &err) == BBS_ERR_RULE, "a local text cannot change source");

    expect(bbs_library_save(&lib, "build/t-lib.json") == BBS_OK, "save the shelf");
    BbsLibrary again;
    memset(&again, 0, sizeof(again));
    rc = bbs_library_load(&again, "build/t-lib.json", &err);
    expect(rc == BBS_OK && again.nbooks == 2 && again.books[0].nmarks == 1, "reload keeps the shelf and the bookmark");
    expect(again.books[0].chapters[0].text == NULL, "uncached swapped chapters stay empty");
    bbs_library_free(&again);
    bbs_candidates_free(hits, n);
    bbs_library_free(&lib);
    free(search_a);
    free(search_b);
}

static void test_ime(void) {
    const char *dict =
        "s|san\t三\t100\n"
        "s|si\t四\t50\n"
        "shu|shu\t书\t80\n"
        "shu|shu\t树\t70\n"
        "lkr|luokeren\t洛克人\t10\n";
    expect(bbs_write_file("build/ime.txt", dict) == BBS_OK, "write a system-format dictionary");
    BbsIme ime;
    int rc = bbs_ime_open(&ime, "build/ime.txt");
    expect(rc == BBS_OK && ime.count == 5, "open the system dictionary format");
    char *hits[9];
    int n = bbs_ime_query(&ime, "shu", hits, 9);
    expect(n == 2 && hits[0] && strcmp(hits[0], "书") == 0 && strcmp(hits[1], "树") == 0, "shu offers 书 before 树");
    for (int i = 0; i < n; i++) free(hits[i]);
    n = bbs_ime_query(&ime, "lkr", hits, 9);
    expect(n == 1 && hits[0] && strcmp(hits[0], "洛克人") == 0, "initials use the abbreviation column");
    for (int i = 0; i < n; i++) free(hits[i]);

    BbsDraft draft;
    bbs_draft_init(&draft, 1);
    bbs_draft_type(&draft, "s");
    bbs_draft_type(&draft, "h");
    bbs_draft_type(&draft, "u");
    expect(strcmp(draft.spell, "shu") == 0, "pinyin collects letters before commit");
    expect(bbs_draft_pick(&draft, &ime, 0) == BBS_OK, "pick the first candidate");
    expect(strcmp(draft.field[BBS_DRAFT_NAME], "书") == 0 && draft.spell[0] == 0, "the character lands in the name");
    bbs_draft_pinyin(&draft, 0);
    bbs_draft_move(&draft, 1);
    bbs_draft_type(&draft, "https://ex.example");
    BbsLibrary lib;
    bbs_library_init(&lib);
    const char *err = NULL;
    rc = bbs_draft_commit(&lib, &draft, &err);
    expect(rc == BBS_OK && lib.nsources == 1 && strcmp(lib.sources[0].name, "书") == 0, "typed source joins the shelf");
    expect(lib.sources[0].url && strcmp(lib.sources[0].url, "https://ex.example") == 0, "typed url is kept");
    bbs_library_free(&lib);
    bbs_ime_close(&ime);
}

int main(void) {
    test_tier();
    test_rules();
    test_import();
    test_library();
    test_ime();
    if (failed) {
        printf("%d failed\n", failed);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
