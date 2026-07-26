#include "store.h"
#include "platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static uint64_t rng_state = 0x123456789abcdefULL;
static uint64_t rng_next(void) {
    uint64_t x = rng_state;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    rng_state = x;
    return x;
}

int main(int argc, char **argv) {
    uint32_t N = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 5000000u;
    const char *dir = argc > 2 ? argv[2] : "./fc_bench_data";

    printf("flashcard engine benchmark -- N=%u cards, dir=%s\n\n", N, dir);

    FcStore *s = fc_store_open(dir);
    if (!s) { fprintf(stderr, "failed to open store\n"); return 1; }

    enum { NDECKS = 8 };
    uint32_t deck_ids[NDECKS];
    for (int i = 0; i < NDECKS; i++) {
        char name[32];
        snprintf(name, sizeof(name), "deck_%d", i);
        deck_ids[i] = fc_deck_create(s, name);
        assert(deck_ids[i] != 0);
    }

    /* ---- insert ---- */
    uint32_t *ids = (uint32_t *)malloc((size_t)N * sizeof(uint32_t));
    if (!ids) { fprintf(stderr, "out of memory for id array\n"); return 1; }

    char fbuf[64], bbuf[128], packed[256];
    double t0 = fc_wall_seconds();
    for (uint32_t i = 0; i < N; i++) {
        snprintf(fbuf, sizeof(fbuf), "Question #%u: term %u", i, (unsigned)(rng_next() % 100000));
        snprintf(bbuf, sizeof(bbuf), "Answer for card %u -- definition text, padding %u", i, (unsigned)(rng_next() % 100000));
        uint32_t plen = fc_pack_basic(packed, sizeof(packed), fbuf, bbuf);
        uint32_t deck = deck_ids[i % NDECKS];
        ids[i] = fc_card_add(s, deck, CARD_BASIC, packed, plen);
        assert(ids[i] != 0);
    }
    double t1 = fc_wall_seconds();
    printf("insert:              %10u cards in %8.3fs  (%10.0f cards/sec)\n", N, t1 - t0, N / (t1 - t0));

    /* ---- correctness spot-check ---- */
    for (uint32_t k = 0; k < 2000; k++) {
        uint32_t i = (uint32_t)(rng_next() % N);
        const void *data; uint32_t len;
        int ok = fc_card_get_content(s, ids[i], &data, &len);
        assert(ok == 0);
        const char *f, *b; uint16_t flen, blen;
        fc_unpack_basic(data, len, &f, &flen, &b, &blen);
        char expect[64];
        int explen = snprintf(expect, sizeof(expect), "Question #%u:", i);
        assert(flen >= (uint16_t)explen);
        assert(memcmp(f, expect, (size_t)explen) == 0);
    }
    printf("correctness:          2000 random round-trip checks passed\n");

    /* ---- random point lookups (the O(1) id-indexed path) ---- */
    uint32_t M = N < 1000000u ? N : 1000000u;
    volatile uint64_t sink = 0;
    t0 = fc_wall_seconds();
    for (uint32_t k = 0; k < M; k++) {
        uint32_t i = (uint32_t)(rng_next() % N);
        const CardRecord *c = fc_card_get(s, ids[i]);
        sink += c->id;
    }
    t1 = fc_wall_seconds();
    printf("random lookup by id: %10u lookups in %8.3fs  (%10.0f lookups/sec, %.1fns avg)\n",
           M, t1 - t0, M / (t1 - t0), (t1 - t0) * 1e9 / M);

    /* ---- reviews, spread across future due days ---- */
    uint32_t R = N < 500000u ? N : 500000u;
    t0 = fc_wall_seconds();
    for (uint32_t k = 0; k < R; k++) {
        uint32_t i = (uint32_t)(rng_next() % N);
        ReviewGrade g = (ReviewGrade)(rng_next() % 4);
        fc_card_review(s, ids[i], g);
    }
    t1 = fc_wall_seconds();
    printf("review/reschedule:   %10u reviews in %8.3fs  (%10.0f reviews/sec)\n", R, t1 - t0, R / (t1 - t0));

    /* ---- due-queue query (the day-bucketed index) ---- */
    t0 = fc_wall_seconds();
    uint32_t due_count = fc_due_cards(s, fc_store_today(s), 0xFFFFFFFFu, NULL, NULL);
    t1 = fc_wall_seconds();
    printf("due-queue query:     %10u due cards   in %8.6fs\n", due_count, t1 - t0);

    /* ---- deck filter (the intrusive-list index) ---- */
    t0 = fc_wall_seconds();
    uint32_t deck0_count = fc_deck_cards(s, deck_ids[0], NULL, NULL);
    t1 = fc_wall_seconds();
    printf("deck filter:         %10u cards       in %8.6fs\n", deck0_count, t1 - t0);

    /* ---- unindexed substring search, for comparison ---- */
    t0 = fc_wall_seconds();
    uint32_t hits = fc_search_text(s, "term 42", 1000, NULL, NULL);
    t1 = fc_wall_seconds();
    printf("substring search:    %10u hits (cap 1000) in %8.3fs  (unindexed, O(n) -- see README)\n", hits, t1 - t0);

    /* ---- footprint ---- */
    FcStoreStats st;
    fc_store_stats(s, &st);
    printf("\nstorage footprint\n");
    printf("  active cards:        %u across %u decks\n", st.card_count, st.deck_count);
    printf("  fixed-record file:   %8.1f MB  (%.1f bytes/card)\n",
           st.fixed_bytes / 1e6, (double)st.fixed_bytes / st.card_count);
    printf("  blob store:          %8.1f MB allocated, %.1f MB used (%.1f bytes/card content)\n",
           st.blob_bytes / 1e6, st.blob_used_bytes / 1e6, (double)st.blob_used_bytes / st.card_count);
    printf("  total on disk:       %8.1f MB  (%.1f bytes/card all-in)\n",
           (st.fixed_bytes + st.blob_used_bytes) / 1e6,
           (double)(st.fixed_bytes + st.blob_used_bytes) / st.card_count);

    (void)sink;
    free(ids);
    fc_store_close(s);
    return 0;
}
