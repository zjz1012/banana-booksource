#include "bbs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void zero(BbsLibrary *lib) { memset(lib, 0, sizeof(*lib)); }

static int open_lib(const char *path, BbsLibrary *lib, const char **err) {
    zero(lib);
    return bbs_library_load(lib, path, err);
}

static int save_lib(const BbsLibrary *lib, const char *path) {
    int rc = bbs_library_save(lib, path);
    if (rc != BBS_OK) fprintf(stderr, "cannot write %s\n", path);
    return rc;
}

static int hits_path(const char *lib, char *out, size_t n) {
    const char *slash = strrchr(lib, '/');
    if (!slash) {
        snprintf(out, n, "hits.json");
        return 1;
    }
    size_t dir = (size_t)(slash - lib);
    if (dir + 11 >= n) return 0;
    memcpy(out, lib, dir + 1);
    memcpy(out + dir + 1, "hits.json", 10);
    return 1;
}

static int cmd_init(const char *path) {
    BbsLibrary lib;
    bbs_library_init(&lib);
    int rc = save_lib(&lib, path);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_import(const char *path, const char *json_path) {
    const char *err = NULL;
    char *text = bbs_read_file(json_path, &err);
    if (!text) {
        fprintf(stderr, "%s\n", err ? err : "read failed");
        return 1;
    }
    BbsLibrary lib;
    int rc = open_lib(path, &lib, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s\n", err ? err : "library");
        free(text);
        return 1;
    }
    rc = bbs_library_import(&lib, text, &err);
    free(text);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    printf("sources=%d\n", lib.nsources);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_sources(const char *path) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) {
        fprintf(stderr, "%s\n", err ? err : "library");
        return 1;
    }
    BbsTier tier;
    bbs_tier_from_system(&tier);
    for (int i = 0; i < lib.nsources; i++) {
        int blocked = bbs_source_blocked(&lib.sources[i], tier.tier);
        printf("%d\t%s\t%s\t%s\n", i, lib.sources[i].enabled ? "on" : "off",
               blocked ? "blocked" : "ready", lib.sources[i].name ? lib.sources[i].name : "");
    }
    bbs_library_free(&lib);
    return 0;
}

static int cmd_enable(const char *path, const char *index, const char *on) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int rc = bbs_library_enable(&lib, atoi(index), strcmp(on, "on") == 0 || strcmp(on, "1") == 0);
    if (rc != BBS_OK) {
        fprintf(stderr, "no such source\n");
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_search(const char *path, const char *key) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) {
        fprintf(stderr, "%s\n", err ? err : "library");
        return 1;
    }
    BbsTier tier;
    bbs_tier_from_system(&tier);
    BbsCandidate *hits = NULL;
    int n = 0;
    int rc = bbs_search(&lib, tier.tier, key, bbs_http_get, NULL, &hits, &n, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    char side[1024];
    if (!hits_path(path, side, sizeof(side)) || bbs_candidates_write(side, hits, n) != BBS_OK) {
        fprintf(stderr, "cannot write search results\n");
        bbs_candidates_free(hits, n);
        bbs_library_free(&lib);
        return 1;
    }
    for (int i = 0; i < n; i++) {
        printf("%d\t%s\t%s\t%s\n", i, hits[i].name ? hits[i].name : "", hits[i].author ? hits[i].author : "",
               hits[i].source_name ? hits[i].source_name : "");
    }
    printf("hits=%d\n", n);
    bbs_candidates_free(hits, n);
    bbs_library_free(&lib);
    return 0;
}

static int cmd_add(const char *path, const char *index) {
    const char *err = NULL;
    char side[1024];
    if (!hits_path(path, side, sizeof(side))) return 1;
    BbsCandidate *hits = NULL;
    int n = 0;
    if (bbs_candidates_read(side, &hits, &n, &err) != BBS_OK) {
        fprintf(stderr, "%s\n", err ? err : "no search results");
        return 1;
    }
    int at = atoi(index);
    if (at < 0 || at >= n) {
        fprintf(stderr, "no such result\n");
        bbs_candidates_free(hits, n);
        return 1;
    }
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) {
        bbs_candidates_free(hits, n);
        return 1;
    }
    BbsTier tier;
    bbs_tier_from_system(&tier);
    int rc = bbs_library_add(&lib, &hits[at], tier.tier, bbs_http_get, NULL, &err);
    bbs_candidates_free(hits, n);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    int book = lib.nbooks - 1;
    int fetched = 0;
    bbs_cache_ahead(&lib, book, tier.tier, 1, bbs_http_get, NULL, &fetched, &err);
    rc = save_lib(&lib, path);
    printf("book=%d\t%s\n", book, lib.books[book].name ? lib.books[book].name : "");
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_books(const char *path) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    printf("font=%d gap=%d paper=%s\n", lib.font, lib.gap, lib.paper ? lib.paper : "");
    for (int i = 0; i < lib.nbooks; i++) {
        const BbsBook *b = &lib.books[i];
        const char *chapter = (b->chapter >= 0 && b->chapter < b->nchapters) ? b->chapters[b->chapter].name : "";
        printf("%d\t%s\t%s\t%s\n", i, b->name ? b->name : "", b->author ? b->author : "", chapter ? chapter : "");
    }
    bbs_library_free(&lib);
    return 0;
}

static int show_read(BbsLibrary *lib, int index, const char **err) {
    if (index < 0 || index >= lib->nbooks) {
        if (err) *err = "no such book";
        return BBS_ERR_RULE;
    }
    BbsBook *b = &lib->books[index];
    if (b->chapter < 0 || b->chapter >= b->nchapters || !b->chapters[b->chapter].text) {
        if (err) *err = "chapter is not cached";
        return BBS_ERR_IO;
    }
    char *page = NULL;
    int pages = 0;
    int rc = bbs_page_slice(b->chapters[b->chapter].text, lib->font, lib->gap, b->page, &page, &pages);
    if (rc != BBS_OK) return rc;
    printf("chapter=%s\npage=%d/%d\npaper=%s\n%s\n", b->chapters[b->chapter].name ? b->chapters[b->chapter].name : "",
           b->page + 1, pages, lib->paper ? lib->paper : "", page ? page : "");
    free(page);
    return BBS_OK;
}

static int turn_book(BbsLibrary *lib, int index, int delta, const char **err) {
    if (index < 0 || index >= lib->nbooks) {
        if (err) *err = "no such book";
        return BBS_ERR_RULE;
    }
    int rc = bbs_book_turn(&lib->books[index], lib->font, lib->gap, delta);
    if (rc != BBS_OK) {
        if (err) *err = "chapter is not cached";
        return rc;
    }
    return show_read(lib, index, err);
}

static int cmd_read(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int rc = show_read(&lib, atoi(index), &err);
    if (rc != BBS_OK) fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_turn(const char *path, const char *index, int delta) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int rc = turn_book(&lib, atoi(index), delta, &err);
    if (rc != BBS_OK) fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
    else rc = save_lib(&lib, path);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_jump(const char *path, const char *index, const char *chapter) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int at = atoi(index);
    int rc = bbs_book_jump(at >= 0 && at < lib.nbooks ? &lib.books[at] : NULL, atoi(chapter));
    if (rc != BBS_OK) {
        fprintf(stderr, "no such chapter\n");
        bbs_library_free(&lib);
        return 1;
    }
    rc = show_read(&lib, at, &err);
    if (rc == BBS_OK) rc = save_lib(&lib, path);
    else fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_toc(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int at = atoi(index);
    if (at < 0 || at >= lib.nbooks) {
        bbs_library_free(&lib);
        return 1;
    }
    BbsBook *b = &lib.books[at];
    for (int i = 0; i < b->nchapters; i++) {
        printf("%d\t%s\t%s\n", i, i == b->chapter ? "*" : "", b->chapters[i].name ? b->chapters[i].name : "");
    }
    bbs_library_free(&lib);
    return 0;
}

static int cmd_mark(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int at = atoi(index);
    int rc = bbs_book_mark(at >= 0 && at < lib.nbooks ? &lib.books[at] : NULL);
    if (rc != BBS_OK) {
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    printf("marks=%d\n", lib.books[at].nmarks);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_marks(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int at = atoi(index);
    if (at < 0 || at >= lib.nbooks) {
        bbs_library_free(&lib);
        return 1;
    }
    BbsBook *b = &lib.books[at];
    for (int i = 0; i < b->nmarks; i++) {
        const char *name = (b->marks[i].chapter >= 0 && b->marks[i].chapter < b->nchapters)
                               ? b->chapters[b->marks[i].chapter].name
                               : "";
        printf("%d\t%s\tpage=%d\n", i, name ? name : "", b->marks[i].page + 1);
    }
    bbs_library_free(&lib);
    return 0;
}

static int cmd_style(const char *path, const char *what, const char *value) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    if (strcmp(what, "font") == 0) bbs_library_style(&lib, atoi(value), -1, NULL);
    else if (strcmp(what, "gap") == 0) bbs_library_style(&lib, 0, atoi(value), NULL);
    else if (strcmp(what, "paper") == 0) bbs_library_style(&lib, 0, -1, value);
    else {
        fprintf(stderr, "style font|gap|paper\n");
        bbs_library_free(&lib);
        return 2;
    }
    int rc = save_lib(&lib, path);
    printf("font=%d gap=%d paper=%s\n", lib.font, lib.gap, lib.paper ? lib.paper : "");
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_txt(const char *path, const char *file) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int rc = bbs_library_add_txt(&lib, file, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    printf("book=%d\n", lib.nbooks - 1);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_swap(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    BbsTier tier;
    bbs_tier_from_system(&tier);
    int rc = bbs_swap_source(&lib, atoi(index), tier.tier, bbs_http_get, NULL, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_cache(const char *path, const char *index, const char *limit) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    BbsTier tier;
    bbs_tier_from_system(&tier);
    int fetched = 0;
    int rc = bbs_cache_ahead(&lib, atoi(index), tier.tier, atoi(limit), bbs_http_get, NULL, &fetched, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    printf("cached=%d\n", fetched);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static int cmd_explore(const char *path, const char *index) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    BbsTier tier;
    bbs_tier_from_system(&tier);
    BbsCandidate *hits = NULL;
    int n = 0;
    int rc = bbs_explore(&lib, atoi(index), tier.tier, bbs_http_get, NULL, &hits, &n, &err);
    if (rc != BBS_OK) {
        fprintf(stderr, "%s: %s\n", bbs_err_name(rc), err ? err : "");
        bbs_library_free(&lib);
        return 1;
    }
    char side[1024];
    if (!hits_path(path, side, sizeof(side)) || bbs_candidates_write(side, hits, n) != BBS_OK) {
        bbs_candidates_free(hits, n);
        bbs_library_free(&lib);
        return 1;
    }
    for (int i = 0; i < n; i++) printf("%d\t%s\t%s\n", i, hits[i].name ? hits[i].name : "", hits[i].author ? hits[i].author : "");
    printf("hits=%d\n", n);
    bbs_candidates_free(hits, n);
    bbs_library_free(&lib);
    return 0;
}

static int cmd_replace(const char *path, const char *pattern, const char *repl) {
    const char *err = NULL;
    BbsLibrary lib;
    if (open_lib(path, &lib, &err) != BBS_OK) return 1;
    int rc = bbs_library_replace(&lib, pattern, repl);
    if (rc != BBS_OK) {
        bbs_library_free(&lib);
        return 1;
    }
    rc = save_lib(&lib, path);
    printf("replaces=%d\n", lib.nreplaces);
    bbs_library_free(&lib);
    return rc == BBS_OK ? 0 : 1;
}

static void library_usage(void) {
    fprintf(stderr,
            "library init PATH\n"
            "library import PATH sources.json\n"
            "library sources PATH\n"
            "library enable PATH INDEX on|off\n"
            "library search PATH KEYWORD\n"
            "library add PATH HIT\n"
            "library books PATH\n"
            "library toc PATH BOOK\n"
            "library read PATH BOOK\n"
            "library next PATH BOOK\n"
            "library prev PATH BOOK\n"
            "library jump PATH BOOK CHAPTER\n"
            "library mark PATH BOOK\n"
            "library marks PATH BOOK\n"
            "library style PATH font|gap|paper VALUE\n"
            "library txt PATH file.txt\n"
            "library swap PATH BOOK\n"
            "library cache PATH BOOK N\n"
            "library explore PATH SOURCE\n"
            "library replace PATH PATTERN REPLACEMENT\n");
}

int bbs_cli_library(int argc, char **argv) {
    if (argc < 1) {
        library_usage();
        return 2;
    }
    const char *cmd = argv[0];
    if (strcmp(cmd, "init") == 0 && argc >= 2) return cmd_init(argv[1]);
    if (strcmp(cmd, "import") == 0 && argc >= 3) return cmd_import(argv[1], argv[2]);
    if (strcmp(cmd, "sources") == 0 && argc >= 2) return cmd_sources(argv[1]);
    if (strcmp(cmd, "enable") == 0 && argc >= 4) return cmd_enable(argv[1], argv[2], argv[3]);
    if (strcmp(cmd, "search") == 0 && argc >= 3) return cmd_search(argv[1], argv[2]);
    if (strcmp(cmd, "add") == 0 && argc >= 3) return cmd_add(argv[1], argv[2]);
    if (strcmp(cmd, "books") == 0 && argc >= 2) return cmd_books(argv[1]);
    if (strcmp(cmd, "toc") == 0 && argc >= 3) return cmd_toc(argv[1], argv[2]);
    if (strcmp(cmd, "read") == 0 && argc >= 3) return cmd_read(argv[1], argv[2]);
    if (strcmp(cmd, "next") == 0 && argc >= 3) return cmd_turn(argv[1], argv[2], 1);
    if (strcmp(cmd, "prev") == 0 && argc >= 3) return cmd_turn(argv[1], argv[2], -1);
    if (strcmp(cmd, "jump") == 0 && argc >= 4) return cmd_jump(argv[1], argv[2], argv[3]);
    if (strcmp(cmd, "mark") == 0 && argc >= 3) return cmd_mark(argv[1], argv[2]);
    if (strcmp(cmd, "marks") == 0 && argc >= 3) return cmd_marks(argv[1], argv[2]);
    if (strcmp(cmd, "style") == 0 && argc >= 4) return cmd_style(argv[1], argv[2], argv[3]);
    if (strcmp(cmd, "txt") == 0 && argc >= 3) return cmd_txt(argv[1], argv[2]);
    if (strcmp(cmd, "swap") == 0 && argc >= 3) return cmd_swap(argv[1], argv[2]);
    if (strcmp(cmd, "cache") == 0 && argc >= 4) return cmd_cache(argv[1], argv[2], argv[3]);
    if (strcmp(cmd, "explore") == 0 && argc >= 3) return cmd_explore(argv[1], argv[2]);
    if (strcmp(cmd, "replace") == 0 && argc >= 4) return cmd_replace(argv[1], argv[2], argv[3]);
    library_usage();
    return 2;
}
