#include "bbs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *board_name(int board) {
    if (board == BBS_BOARD_RGDS) return "rgds";
    if (board == BBS_BOARD_PLUS) return "rgds-plus";
    return "unknown";
}

static const char *tier_name(int tier) {
    if (tier >= BBS_TIER_WEBVIEW) return "webview";
    if (tier >= BBS_TIER_SCRIPT) return "script";
    return "static";
}

static int cmd_tier(void) {
    BbsTier t;
    bbs_tier_from_system(&t);
    printf("board=%s\nmem_kb=%ld\ntier=%s\nreason=%s\n", board_name(t.board), t.mem_kb, tier_name(t.tier), t.reason);
    return 0;
}

static int cmd_apply(int argc, char **argv) {
    const char *rule = NULL;
    const char *html_path = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--rule") == 0 && i + 1 < argc) rule = argv[++i];
        else if (strcmp(argv[i], "--html") == 0 && i + 1 < argc) html_path = argv[++i];
    }
    if (!rule || !html_path) {
        fprintf(stderr, "usage: banana-booksource apply --rule RULE --html FILE\n");
        return 2;
    }
    const char *err = NULL;
    char *doc = bbs_read_file(html_path, &err);
    if (!doc) {
        fprintf(stderr, "%s\n", err ? err : "read failed");
        return 1;
    }
    BbsTier t;
    bbs_tier_from_system(&t);
    char *out = NULL;
    int rc = bbs_rule_apply(rule, doc, t.tier, &out, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        free(doc);
        free(out);
        return 1;
    }
    printf("%s\n", out ? out : "");
    free(out);
    free(doc);
    return 0;
}

static int cmd_check(const char *path) {
    const char *err = NULL;
    char *text = bbs_read_file(path, &err);
    if (!text) {
        fprintf(stderr, "%s\n", err ? err : "read failed");
        return 1;
    }
    BbsSource *sources = NULL;
    int count = 0;
    int rc = bbs_source_load(text, &sources, &count, &err);
    free(text);
    if (rc != BBS_OK) {
        fprintf(stderr, "parse: %s\n", err ? err : "");
        return 1;
    }
    BbsTier t;
    bbs_tier_from_system(&t);
    printf("tier=%s sources=%d\n", tier_name(t.tier), count);
    for (int i = 0; i < count; i++) {
        int blocked = bbs_source_blocked(&sources[i], t.tier);
        int need = bbs_rule_min_tier(sources[i].content_rule);
        const char *state = "static";
        if (blocked) state = "blocked";
        else if (need >= BBS_TIER_SCRIPT) state = "engine";
        printf("%d\t%s\t%s\n", i + 1, state, sources[i].name ? sources[i].name : "");
    }
    bbs_source_free(sources, count);
    return 0;
}

static void usage(void) {
    fprintf(stderr,
            "banana-booksource — standalone BananaOS book-source port\n"
            "  tier\n"
            "  check sources.json\n"
            "  apply --rule RULE --html FILE\n"
            "  library init|import|sources|search|add|books|read|...\n"
            "BBS_TIER=static|script|webview  BBS_MODEL=...  BBS_MEM_KB=...\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        usage();
        return 2;
    }
    if (strcmp(argv[1], "tier") == 0) return cmd_tier();
    if (strcmp(argv[1], "check") == 0 && argc >= 3) return cmd_check(argv[2]);
    if (strcmp(argv[1], "apply") == 0) return cmd_apply(argc - 2, argv + 2);
    if (strcmp(argv[1], "library") == 0) return bbs_cli_library(argc - 2, argv + 2);
    usage();
    return 2;
}
