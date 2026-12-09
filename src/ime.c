#include "bbs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *system_dicts[] = {
    "/data/banana/ime.dict",
    "/data/pinyin-loader/ime.dict",
    "/usr/share/banana/ime.dict",
    "/banana/ime.dict",
    NULL};

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n + 1);
    return d;
}

void bbs_ime_close(BbsIme *ime) {
    if (!ime) return;
    free(ime->blob);
    free(ime->abbr);
    free(ime->spell);
    free(ime->text);
    free(ime->freq);
    free(ime->path);
    memset(ime, 0, sizeof(*ime));
}

static int starts_ci(const char *s, const char *prefix) {
    if (!s || !prefix) return 0;
    while (*prefix) {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return 0;
        s++;
        prefix++;
    }
    return 1;
}

int bbs_ime_open(BbsIme *ime, const char *path) {
    memset(ime, 0, sizeof(*ime));
    const char *chosen = path;
    if (!chosen || !chosen[0]) {
        const char *env = getenv("BBS_IME_DICT");
        if (env && env[0]) chosen = env;
    }
    if (!chosen || !chosen[0]) {
        for (int i = 0; system_dicts[i]; i++) {
            FILE *probe = fopen(system_dicts[i], "rb");
            if (probe) {
                fclose(probe);
                chosen = system_dicts[i];
                break;
            }
        }
    }
    if (!chosen) return BBS_ERR_IO;
    const char *err = NULL;
    char *blob = bbs_read_file(chosen, &err);
    if (!blob) return BBS_ERR_IO;
    int lines = 0;
    for (char *p = blob; *p; p++)
        if (*p == '\n') lines++;
    ime->abbr = calloc((size_t)(lines > 0 ? lines : 1), sizeof(char *));
    ime->spell = calloc((size_t)(lines > 0 ? lines : 1), sizeof(char *));
    ime->text = calloc((size_t)(lines > 0 ? lines : 1), sizeof(char *));
    ime->freq = calloc((size_t)(lines > 0 ? lines : 1), sizeof(int));
    if (!ime->abbr || !ime->spell || !ime->text || !ime->freq) {
        free(blob);
        bbs_ime_close(ime);
        return BBS_ERR_IO;
    }
    ime->blob = blob;
    ime->path = dup_str(chosen);
    char *p = blob;
    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (p[0] && p[0] != '#') {
            char *tab = strchr(p, '\t');
            char *tab2 = tab ? strchr(tab + 1, '\t') : NULL;
            if (tab && tab2) {
                *tab = 0;
                *tab2 = 0;
                char *bar = strchr(p, '|');
                char *spell = p;
                char *abbr = p;
                if (bar) {
                    *bar = 0;
                    spell = bar + 1;
                }
                if (spell[0] && tab[1]) {
                    ime->abbr[ime->count] = abbr;
                    ime->spell[ime->count] = spell;
                    ime->text[ime->count] = tab + 1;
                    ime->freq[ime->count] = atoi(tab2 + 1);
                    ime->count++;
                }
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return ime->count > 0 ? BBS_OK : BBS_ERR_PARSE;
}

int bbs_ime_query(const BbsIme *ime, const char *spell, char **out, int cap) {
    if (!ime || !spell || !spell[0] || cap <= 0) return 0;
    int slot[9];
    int rank[9];
    int freq[9];
    int n = 0;
    int limit = cap < 9 ? cap : 9;
    for (int i = 0; i < ime->count; i++) {
        int r = 3;
        if (starts_ci(ime->spell[i], spell)) r = strcmp(ime->spell[i], spell) == 0 ? 0 : 1;
        else if (ime->abbr[i] && ime->abbr[i] != ime->spell[i] && starts_ci(ime->abbr[i], spell)) r = 2;
        else continue;
        int worse = 0;
        int place = n;
        for (int s = 0; s < n; s++) {
            if (ime->text[slot[s]] && strcmp(ime->text[slot[s]], ime->text[i]) == 0) {
                worse = 1;
                break;
            }
            if (r < rank[s] || (r == rank[s] && ime->freq[i] > freq[s])) {
                place = s;
                break;
            }
        }
        if (worse) continue;
        if (place == n && n == limit) continue;
        int last = n < limit ? n : limit - 1;
        for (int s = last; s > place; s--) {
            slot[s] = slot[s - 1];
            rank[s] = rank[s - 1];
            freq[s] = freq[s - 1];
        }
        slot[place] = i;
        rank[place] = r;
        freq[place] = ime->freq[i];
        if (n < limit) n++;
    }
    for (int i = 0; i < n; i++) out[i] = dup_str(ime->text[slot[i]]);
    return n;
}

const char *bbs_draft_label(int field) {
    switch (field) {
        case BBS_DRAFT_NAME: return "名称";
        case BBS_DRAFT_URL: return "网址";
        case BBS_DRAFT_SEARCH: return "搜索";
        case BBS_DRAFT_LIST: return "列表";
        case BBS_DRAFT_NAME_RULE: return "书名";
        case BBS_DRAFT_CONTENT: return "正文";
        default: return "";
    }
}

void bbs_draft_init(BbsDraft *draft, int pinyin) {
    memset(draft, 0, sizeof(*draft));
    draft->pinyin = pinyin ? 1 : 0;
    snprintf(draft->field[BBS_DRAFT_SEARCH], sizeof(draft->field[BBS_DRAFT_SEARCH]), "/search?q={{key}}");
    snprintf(draft->field[BBS_DRAFT_LIST], sizeof(draft->field[BBS_DRAFT_LIST]), ".book-item");
    snprintf(draft->field[BBS_DRAFT_NAME_RULE], sizeof(draft->field[BBS_DRAFT_NAME_RULE]), "h3 a@text");
    snprintf(draft->field[BBS_DRAFT_CONTENT], sizeof(draft->field[BBS_DRAFT_CONTENT]), "#content@text");
}

static void append_field(BbsDraft *draft, const char *text) {
    if (!text || !text[0]) return;
    char *dest = draft->field[draft->at];
    size_t n = strlen(dest);
    size_t add = strlen(text);
    if (n + add >= sizeof(draft->field[0])) add = sizeof(draft->field[0]) - 1 - n;
    memcpy(dest + n, text, add);
    dest[n + add] = 0;
}

static int is_spell_letter(const char *text) {
    return text && text[0] && !text[1] && ((text[0] >= 'a' && text[0] <= 'z') || (text[0] >= 'A' && text[0] <= 'Z'));
}

void bbs_draft_type(BbsDraft *draft, const char *text) {
    if (!draft || !text || !text[0]) return;
    if (draft->pinyin && is_spell_letter(text)) {
        size_t n = strlen(draft->spell);
        if (n + 1 < sizeof(draft->spell)) {
            draft->spell[n] = (char)tolower((unsigned char)text[0]);
            draft->spell[n + 1] = 0;
        }
        return;
    }
    append_field(draft, text);
}

static void pop_utf8(char *s) {
    size_t n = strlen(s);
    if (!n) return;
    n--;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    s[n] = 0;
}

void bbs_draft_backspace(BbsDraft *draft) {
    if (!draft) return;
    if (draft->spell[0]) pop_utf8(draft->spell);
    else pop_utf8(draft->field[draft->at]);
}

int bbs_draft_pick(BbsDraft *draft, const BbsIme *ime, int index) {
    if (!draft || !ime || index < 0) return BBS_ERR_RULE;
    char *hits[9];
    int n = bbs_ime_query(ime, draft->spell, hits, 9);
    int rc = BBS_ERR_RULE;
    if (index < n && hits[index]) {
        append_field(draft, hits[index]);
        draft->spell[0] = 0;
        rc = BBS_OK;
    }
    for (int i = 0; i < n; i++) free(hits[i]);
    return rc;
}

void bbs_draft_space(BbsDraft *draft, const BbsIme *ime) {
    if (!draft) return;
    if (draft->pinyin && draft->spell[0]) {
        if (bbs_draft_pick(draft, ime, 0) != BBS_OK) {
            append_field(draft, draft->spell);
            draft->spell[0] = 0;
        }
        return;
    }
    append_field(draft, " ");
}

void bbs_draft_move(BbsDraft *draft, int delta) {
    if (!draft) return;
    draft->spell[0] = 0;
    int n = BBS_DRAFT_FIELDS;
    draft->at = (draft->at + delta + n) % n;
}

void bbs_draft_pinyin(BbsDraft *draft, int on) {
    if (!draft) return;
    draft->pinyin = on ? 1 : 0;
    if (!on) draft->spell[0] = 0;
}

int bbs_draft_commit(BbsLibrary *lib, const BbsDraft *draft, const char **err) {
    if (!lib || !draft || !draft->field[BBS_DRAFT_NAME][0] || !draft->field[BBS_DRAFT_URL][0]) {
        if (err) *err = "a source needs a name and a url";
        return BBS_ERR_RULE;
    }
    BbsSource *grown = realloc(lib->sources, (size_t)(lib->nsources + 1) * sizeof(BbsSource));
    if (!grown) return BBS_ERR_IO;
    lib->sources = grown;
    BbsSource *s = &lib->sources[lib->nsources++];
    memset(s, 0, sizeof(*s));
    s->enabled = 1;
    s->name = dup_str(draft->field[BBS_DRAFT_NAME]);
    s->url = dup_str(draft->field[BBS_DRAFT_URL]);
    s->search_url = dup_str(draft->field[BBS_DRAFT_SEARCH]);
    s->book_list = dup_str(draft->field[BBS_DRAFT_LIST]);
    s->name_rule = dup_str(draft->field[BBS_DRAFT_NAME_RULE]);
    s->content_rule = dup_str(draft->field[BBS_DRAFT_CONTENT]);
    return BBS_OK;
}
