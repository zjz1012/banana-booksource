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

int main(void) {
    test_tier();
    test_rules();
    test_import();
    if (failed) {
        printf("%d failed\n", failed);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
