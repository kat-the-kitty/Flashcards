#include "store.h"
#include "platform.h"
#include "scheduler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define FC_MAGIC_CARDS "FCcard01"
#define FC_MAGIC_DECKS "FCdeck01"
#define FC_MAGIC_BLOB  "FCblob01"
#define FC_VERSION 1u

#define INITIAL_CARD_CAPACITY 65536u
#define INITIAL_DECK_CAPACITY 256u
#define INITIAL_BLOB_BYTES    (16u * 1024u * 1024u)

/* ~22.4 years of due-date horizon in a flat, always-in-cache 32KB table.
 * due_day is relative to the store's own creation date (epoch_day), so
 * a fresh store always gets the full horizon starting from "today". */
#define DUE_BUCKET_DAYS 8192
#define DUE_TABLE_BYTES ((uint64_t)DUE_BUCKET_DAYS * sizeof(uint32_t))

/* Internal-only marker, deliberately not exposed via card.h's CardFlags:
 * distinguishes "free slot, reachable only via the free list" from any
 * real (possibly zero) user-facing flag combination. */
#define SLOT_FREE (1u << 7)

#pragma pack(push, 1)
typedef struct {
    char     magic[8];
    uint32_t version;
    uint32_t capacity;     /* allocated CardRecord slots */
    uint32_t count;        /* issued slots incl. slot 0, which is reserved/unused */
    uint32_t free_head;    /* 0 = none */
    uint32_t active_count;
    int64_t  epoch_day;    /* unix day this store was created */
    uint8_t  _reserved[28];
} CardFileHeader;
#pragma pack(pop)
_Static_assert(sizeof(CardFileHeader) == 64, "header must stay one cache line");

#pragma pack(push, 1)
typedef struct {
    char     magic[8];
    uint32_t version;
    uint32_t capacity;
    uint32_t count;
    uint8_t  _reserved[44];
} DeckFileHeader;
#pragma pack(pop)
_Static_assert(sizeof(DeckFileHeader) == 64, "header must stay one cache line");

#pragma pack(push, 1)
typedef struct {
    char     magic[8];
    uint32_t version;
    uint64_t write_offset;
    uint8_t  _reserved[44];
} BlobFileHeader;
#pragma pack(pop)
_Static_assert(sizeof(BlobFileHeader) == 64, "header must stay one cache line");

struct FcStore {
    fc_mmap_t cards_map, decks_map, blob_map;

    CardFileHeader *cards_hdr;
    uint32_t       *due_buckets;
    CardRecord     *cards;

    DeckFileHeader *decks_hdr;
    DeckRecord     *decks;

    BlobFileHeader *blob_hdr;
    uint8_t        *blob;
};

static uint64_t cards_records_offset(void) { return sizeof(CardFileHeader) + DUE_TABLE_BYTES; }
static uint64_t cards_file_size(uint32_t capacity) { return cards_records_offset() + (uint64_t)capacity * sizeof(CardRecord); }
static uint64_t decks_file_size(uint32_t capacity) { return sizeof(DeckFileHeader) + (uint64_t)capacity * sizeof(DeckRecord); }
static uint64_t blob_file_size(uint64_t bytes) { return sizeof(BlobFileHeader) + bytes; }

static void refresh_cards(FcStore *s) {
    s->cards_hdr   = (CardFileHeader *)s->cards_map.base;
    s->due_buckets = (uint32_t *)((uint8_t *)s->cards_map.base + sizeof(CardFileHeader));
    s->cards       = (CardRecord *)((uint8_t *)s->cards_map.base + cards_records_offset());
}
static void refresh_decks(FcStore *s) {
    s->decks_hdr = (DeckFileHeader *)s->decks_map.base;
    s->decks     = (DeckRecord *)((uint8_t *)s->decks_map.base + sizeof(DeckFileHeader));
}
static void refresh_blob(FcStore *s) {
    s->blob_hdr = (BlobFileHeader *)s->blob_map.base;
    s->blob     = (uint8_t *)s->blob_map.base + sizeof(BlobFileHeader);
}

static int32_t clamp_due_day(int32_t d) {
    if (d < 0) return 0;
    if (d > DUE_BUCKET_DAYS - 1) return DUE_BUCKET_DAYS - 1;
    return d;
}

static int ensure_card_capacity(FcStore *s) {
    CardFileHeader *h = s->cards_hdr;
    if (h->free_head != 0 || h->count < h->capacity) return 0; /* room available */
    uint32_t new_cap = h->capacity == 0 ? INITIAL_CARD_CAPACITY : h->capacity * 2;
    if (fc_grow(&s->cards_map, cards_file_size(new_cap)) != 0) return -1;
    refresh_cards(s);
    s->cards_hdr->capacity = new_cap;
    return 0;
}

static int ensure_deck_capacity(FcStore *s) {
    DeckFileHeader *h = s->decks_hdr;
    if (h->count < h->capacity) return 0;
    uint32_t new_cap = h->capacity == 0 ? INITIAL_DECK_CAPACITY : h->capacity * 2;
    if (fc_grow(&s->decks_map, decks_file_size(new_cap)) != 0) return -1;
    refresh_decks(s);
    s->decks_hdr->capacity = new_cap;
    return 0;
}

static int ensure_blob_space(FcStore *s, uint32_t needed) {
    BlobFileHeader *h = s->blob_hdr;
    uint64_t have = s->blob_map.size - sizeof(BlobFileHeader);
    if (h->write_offset + needed <= have) return 0;
    uint64_t new_bytes = have * 2;
    if (new_bytes < h->write_offset + needed) new_bytes = h->write_offset + needed;
    if (fc_grow(&s->blob_map, blob_file_size(new_bytes)) != 0) return -1;
    refresh_blob(s);
    return 0;
}

/* --- intrusive list helpers --- */

static void deck_unlink(FcStore *s, CardRecord *c) {
    DeckRecord *d = &s->decks[c->deck_id];
    if (c->prev_in_deck) s->cards[c->prev_in_deck].next_in_deck = c->next_in_deck;
    else d->head_card = c->next_in_deck;
    if (c->next_in_deck) s->cards[c->next_in_deck].prev_in_deck = c->prev_in_deck;
    else d->tail_card = c->prev_in_deck;
    d->card_count--;
}

static void deck_link_front(FcStore *s, CardRecord *c, uint32_t deck_id) {
    DeckRecord *d = &s->decks[deck_id];
    c->deck_id = deck_id;
    c->prev_in_deck = 0;
    c->next_in_deck = d->head_card;
    if (d->head_card) s->cards[d->head_card].prev_in_deck = c->id;
    d->head_card = c->id;
    if (d->tail_card == 0) d->tail_card = c->id;
    d->card_count++;
}

static void due_unlink(FcStore *s, CardRecord *c) {
    int32_t bucket = clamp_due_day(c->due_day);
    if (c->prev_in_due) s->cards[c->prev_in_due].next_in_due = c->next_in_due;
    else s->due_buckets[bucket] = c->next_in_due;
    if (c->next_in_due) s->cards[c->next_in_due].prev_in_due = c->prev_in_due;
}

static void due_link(FcStore *s, CardRecord *c, int32_t day) {
    int32_t bucket = clamp_due_day(day);
    c->due_day = bucket;
    c->prev_in_due = 0;
    c->next_in_due = s->due_buckets[bucket];
    if (s->due_buckets[bucket]) s->cards[s->due_buckets[bucket]].prev_in_due = c->id;
    s->due_buckets[bucket] = c->id;
}

/* --- lifecycle --- */

static int init_fresh_cards(fc_mmap_t *m) {
    CardFileHeader *h = (CardFileHeader *)m->base;
    memcpy(h->magic, FC_MAGIC_CARDS, 8);
    h->version = FC_VERSION;
    h->capacity = 0;
    h->count = 1;           /* slot 0 reserved as "none" sentinel */
    h->free_head = 0;
    h->active_count = 0;
    h->epoch_day = fc_unix_day();
    return 0;
}
static int init_fresh_decks(fc_mmap_t *m) {
    DeckFileHeader *h = (DeckFileHeader *)m->base;
    memcpy(h->magic, FC_MAGIC_DECKS, 8);
    h->version = FC_VERSION;
    h->capacity = 0;
    h->count = 1;            /* slot 0 reserved */
    return 0;
}
static int init_fresh_blob(fc_mmap_t *m) {
    BlobFileHeader *h = (BlobFileHeader *)m->base;
    memcpy(h->magic, FC_MAGIC_BLOB, 8);
    h->version = FC_VERSION;
    h->write_offset = 0;
    return 0;
}

static char *join_path(const char *dir, const char *name) {
    size_t dl = strlen(dir);
    int need_sep = (dl > 0 && dir[dl - 1] != '/' && dir[dl - 1] != '\\');
    size_t total = dl + (size_t)need_sep + strlen(name) + 1;
    char *out = (char *)malloc(total);
    if (!out) return NULL;
    memcpy(out, dir, dl);
    size_t pos = dl;
    if (need_sep) out[pos++] = '/';
    memcpy(out + pos, name, strlen(name) + 1);
    return out;
}

FcStore *fc_store_open(const char *dir) {
    if (fc_ensure_dir(dir) != 0) return NULL;

    FcStore *s = (FcStore *)calloc(1, sizeof(FcStore));
    if (!s) return NULL;

    char *cards_path = join_path(dir, "cards.dat");
    char *decks_path = join_path(dir, "decks.dat");
    char *blob_path  = join_path(dir, "blob.dat");
    if (!cards_path || !decks_path || !blob_path) goto fail_paths;

    int cards_is_new = 0, decks_is_new = 0, blob_is_new = 0;
    {
        /* fc_open can't tell us "created vs existing" directly, so peek
         * with a size check before opening: 0-byte means fresh. This is
         * racy only in the "two processes open the same brand-new dir
         * simultaneously" sense, which this single-user local engine
         * doesn't need to defend against. */
        FILE *f;
        f = fopen(cards_path, "rb"); cards_is_new = !f; if (f) fclose(f);
        f = fopen(decks_path, "rb"); decks_is_new = !f; if (f) fclose(f);
        f = fopen(blob_path,  "rb"); blob_is_new  = !f; if (f) fclose(f);
    }

    if (fc_open(cards_path, &s->cards_map, cards_file_size(0)) != 0) goto fail_paths;
    if (fc_open(decks_path, &s->decks_map, decks_file_size(0)) != 0) goto fail_cards;
    if (fc_open(blob_path,  &s->blob_map,  blob_file_size(INITIAL_BLOB_BYTES)) != 0) goto fail_decks;

    refresh_cards(s);
    refresh_decks(s);
    refresh_blob(s);

    if (cards_is_new) init_fresh_cards(&s->cards_map);
    if (decks_is_new) init_fresh_decks(&s->decks_map);
    if (blob_is_new)  init_fresh_blob(&s->blob_map);

    free(cards_path); free(decks_path); free(blob_path);
    return s;

fail_decks:
    fc_close(&s->decks_map);
fail_cards:
    fc_close(&s->cards_map);
fail_paths:
    free(cards_path); free(decks_path); free(blob_path);
    free(s);
    return NULL;
}

void fc_store_close(FcStore *s) {
    if (!s) return;
    fc_flush(&s->cards_map);
    fc_flush(&s->decks_map);
    fc_flush(&s->blob_map);
    fc_close(&s->cards_map);
    fc_close(&s->decks_map);
    fc_close(&s->blob_map);
    free(s);
}

int32_t fc_store_today(FcStore *s) {
    return clamp_due_day((int32_t)(fc_unix_day() - s->cards_hdr->epoch_day));
}

/* --- decks --- */

uint32_t fc_deck_create(FcStore *s, const char *name) {
    if (ensure_deck_capacity(s) != 0) return 0;
    uint32_t id = s->decks_hdr->count++;
    DeckRecord *d = &s->decks[id];
    memset(d, 0, sizeof(*d));
    d->id = id;
    size_t n = strlen(name);
    if (n > 47) n = 47;
    memcpy(d->name, name, n);
    d->name[n] = '\0';
    return id;
}

int fc_deck_rename(FcStore *s, uint32_t deck_id, const char *name) {
    if (deck_id == 0 || deck_id >= s->decks_hdr->count) return -1;
    DeckRecord *d = &s->decks[deck_id];
    size_t n = strlen(name);
    if (n > 47) n = 47;
    memcpy(d->name, name, n);
    d->name[n] = '\0';
    return 0;
}

uint32_t fc_deck_list(FcStore *s, FcDeckVisitor cb, void *user) {
    uint32_t found = 0;
    for (uint32_t id = 1; id < s->decks_hdr->count; id++) {
        found++;
        if (cb && cb(&s->decks[id], user)) return found;
    }
    return found;
}

/* --- cards --- */

uint32_t fc_card_add(FcStore *s, uint32_t deck_id, CardType type,
                      const void *content, uint32_t content_len) {
    if (deck_id == 0 || deck_id >= s->decks_hdr->count) return 0;
    if (ensure_blob_space(s, content_len) != 0) return 0;
    if (ensure_card_capacity(s) != 0) return 0;

    uint64_t offset = s->blob_hdr->write_offset;
    memcpy(s->blob + offset, content, content_len);
    s->blob_hdr->write_offset += content_len;

    CardFileHeader *h = s->cards_hdr;
    uint32_t id;
    if (h->free_head != 0) {
        id = h->free_head;
        h->free_head = s->cards[id].next_in_deck;
    } else {
        id = h->count++;
    }

    CardRecord *c = &s->cards[id];
    memset(c, 0, sizeof(*c));
    c->id = id;
    c->content_offset = offset;
    c->content_length = content_len;
    c->card_type = (uint8_t)type;
    c->ease_factor = 2500;
    c->created_day = (uint32_t)fc_store_today(s);

    deck_link_front(s, c, deck_id);
    due_link(s, c, fc_store_today(s)); /* new cards are due immediately */

    h->active_count++;
    return id;
}

static int slot_is_active(FcStore *s, uint32_t id) {
    if (id == 0 || id >= s->cards_hdr->count) return 0;
    return (s->cards[id].flags & SLOT_FREE) == 0;
}

const CardRecord *fc_card_get(FcStore *s, uint32_t id) {
    if (!slot_is_active(s, id)) return NULL;
    return &s->cards[id];
}

int fc_card_get_content(FcStore *s, uint32_t id, const void **data, uint32_t *len) {
    if (!slot_is_active(s, id)) return -1;
    CardRecord *c = &s->cards[id];
    if (c->content_offset + c->content_length > s->blob_hdr->write_offset) return -1; /* corrupt */
    *data = s->blob + c->content_offset;
    *len = c->content_length;
    return 0;
}

int fc_card_delete(FcStore *s, uint32_t id) {
    if (!slot_is_active(s, id)) return -1;
    CardRecord *c = &s->cards[id];
    deck_unlink(s, c);
    due_unlink(s, c);
    c->flags = SLOT_FREE;
    c->next_in_deck = s->cards_hdr->free_head; /* reuse field as free-list link */
    s->cards_hdr->free_head = id;
    s->cards_hdr->active_count--;
    return 0;
}

int fc_card_move_deck(FcStore *s, uint32_t id, uint32_t new_deck_id) {
    if (!slot_is_active(s, id)) return -1;
    if (new_deck_id == 0 || new_deck_id >= s->decks_hdr->count) return -1;
    CardRecord *c = &s->cards[id];
    deck_unlink(s, c);
    deck_link_front(s, c, new_deck_id);
    return 0;
}

int fc_card_review(FcStore *s, uint32_t id, ReviewGrade grade) {
    if (!slot_is_active(s, id)) return -1;
    CardRecord *c = &s->cards[id];

    SchedulingState cur = { c->interval_days, c->ease_factor, c->repetitions, c->lapses, c->flags };
    SchedulingState next = fc_schedule_next(cur, grade);

    due_unlink(s, c);
    c->interval_days = next.interval_days;
    c->ease_factor = next.ease_factor;
    c->repetitions = next.repetitions;
    c->lapses = next.lapses;
    c->flags = next.flags;
    due_link(s, c, fc_store_today(s) + next.interval_days);
    return 0;
}

/* --- queries --- */

uint32_t fc_due_cards(FcStore *s, int32_t as_of_day, uint32_t max, FcCardVisitor cb, void *user) {
    int32_t last = clamp_due_day(as_of_day);
    uint32_t found = 0;
    for (int32_t day = 0; day <= last; day++) {
        uint32_t id = s->due_buckets[day];
        while (id) {
            CardRecord *c = &s->cards[id];
            uint32_t next = c->next_in_due; /* read before cb, in case cb mutates */
            if (!(c->flags & FLAG_SUSPENDED)) {
                found++;
                if (cb && cb(c, user)) return found;
                if (found >= max) return found;
            }
            id = next;
        }
    }
    return found;
}

uint32_t fc_due_cards_in_deck(FcStore *s, uint32_t deck_id, int32_t as_of_day, uint32_t max, FcCardVisitor cb, void *user) {
    int32_t last = clamp_due_day(as_of_day);
    uint32_t found = 0;
    for (int32_t day = 0; day <= last; day++) {
        uint32_t id = s->due_buckets[day];
        while (id) {
            CardRecord *c = &s->cards[id];
            uint32_t next = c->next_in_due;
            if (c->deck_id == deck_id && !(c->flags & FLAG_SUSPENDED)) {
                found++;
                if (cb && cb(c, user)) return found;
                if (found >= max) return found;
            }
            id = next;
        }
    }
    return found;
}

uint32_t fc_deck_cards(FcStore *s, uint32_t deck_id, FcCardVisitor cb, void *user) {
    if (deck_id == 0 || deck_id >= s->decks_hdr->count) return 0;
    uint32_t found = 0;
    uint32_t id = s->decks[deck_id].head_card;
    while (id) {
        CardRecord *c = &s->cards[id];
        found++;
        if (cb && cb(c, user)) return found;
        id = c->next_in_deck;
    }
    return found;
}

static int ci_contains(const char *hay, uint32_t hay_len, const char *needle, size_t needle_len) {
    if (needle_len == 0 || needle_len > hay_len) return 0;
    for (uint32_t i = 0; i + needle_len <= hay_len; i++) {
        size_t j = 0;
        for (; j < needle_len; j++) {
            if (tolower((unsigned char)hay[i + j]) != tolower((unsigned char)needle[j])) break;
        }
        if (j == needle_len) return 1;
    }
    return 0;
}

uint32_t fc_search_text(FcStore *s, const char *needle, uint32_t max, FcCardVisitor cb, void *user) {
    size_t needle_len = strlen(needle);
    uint32_t found = 0;
    for (uint32_t id = 1; id < s->cards_hdr->count; id++) {
        CardRecord *c = &s->cards[id];
        if (c->flags & SLOT_FREE) continue;
        const char *text = (const char *)(s->blob + c->content_offset);
        if (ci_contains(text, c->content_length, needle, needle_len)) {
            found++;
            if (cb && cb(c, user)) return found;
            if (found >= max) return found;
        }
    }
    return found;
}

/* --- CARD_BASIC packing: [u16 front_len][front][u16 back_len][back] --- */

uint32_t fc_pack_basic(void *buf, uint32_t buf_size, const char *front, const char *back) {
    uint16_t flen = (uint16_t)strlen(front);
    uint16_t blen = (uint16_t)strlen(back);
    uint32_t needed = (uint32_t)(2 + flen + 2 + blen);
    if (buf_size < needed) return 0;
    uint8_t *p = (uint8_t *)buf;
    memcpy(p, &flen, 2);
    memcpy(p + 2, front, flen);
    memcpy(p + 2 + flen, &blen, 2);
    memcpy(p + 2 + flen + 2, back, blen);
    return needed;
}

void fc_unpack_basic(const void *blob, uint32_t len,
                      const char **front, uint16_t *front_len,
                      const char **back, uint16_t *back_len) {
    (void)len;
    const uint8_t *p = (const uint8_t *)blob;
    uint16_t flen; memcpy(&flen, p, 2);
    *front = (const char *)(p + 2);
    *front_len = flen;
    uint16_t blen; memcpy(&blen, p + 2 + flen, 2);
    *back = (const char *)(p + 2 + flen + 2);
    *back_len = blen;
}

void fc_store_stats(FcStore *s, FcStoreStats *out) {
    out->card_count = s->cards_hdr->active_count;
    out->deck_count = s->decks_hdr->count - 1;
    out->fixed_bytes = s->cards_map.size - cards_records_offset();
    out->blob_bytes = s->blob_map.size - sizeof(BlobFileHeader);
    out->blob_used_bytes = s->blob_hdr->write_offset;
}
