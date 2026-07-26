#ifndef FC_STORE_H
#define FC_STORE_H

#include <stdint.h>
#include "card.h"

typedef struct FcStore FcStore;

/* Opens (creating dir and its three data files if absent):
 *   cards.dat  -- header + due-bucket index + fixed CardRecord array
 *   decks.dat  -- header + fixed DeckRecord array
 *   blob.dat   -- header + append-only variable-length content
 * dir's parent must already exist (this creates one path component, not
 * a full mkdir -p). Returns NULL on failure. */
FcStore *fc_store_open(const char *dir);
void     fc_store_close(FcStore *s);

/* --- decks --- */
uint32_t fc_deck_create(FcStore *s, const char *name);
int      fc_deck_rename(FcStore *s, uint32_t deck_id, const char *name);

/* Visits every deck in creation order. cb optional (NULL just counts).
 * Returning nonzero from cb stops early. Returns count visited. */
typedef int (*FcDeckVisitor)(const DeckRecord *deck, void *user);
uint32_t fc_deck_list(FcStore *s, FcDeckVisitor cb, void *user);

/* --- cards ---
 * content is copied into the blob store; caller retains ownership of
 * the buffer passed in. For CARD_BASIC, pack it with fc_pack_basic. */
uint32_t fc_card_add(FcStore *s, uint32_t deck_id, CardType type,
                      const void *content, uint32_t content_len);
const CardRecord *fc_card_get(FcStore *s, uint32_t id);
int      fc_card_get_content(FcStore *s, uint32_t id, const void **data, uint32_t *len);
int      fc_card_delete(FcStore *s, uint32_t id);
int      fc_card_move_deck(FcStore *s, uint32_t id, uint32_t new_deck_id);

/* Applies a review grade via the scheduler and re-files the card into
 * its new due bucket. Returns 0 on success. */
int      fc_card_review(FcStore *s, uint32_t id, ReviewGrade grade);

/* Store-relative "today", already clamped to the due-bucket index range.
 * Pass this (or an earlier day) as as_of_day to fc_due_cards. */
int32_t  fc_store_today(FcStore *s);

/* --- queries ---
 * cb is optional (NULL just counts matches without visiting them).
 * Returning nonzero from cb stops the walk early. All three return the
 * number of cards visited (or that would have been, when cb is NULL up
 * to max). */
typedef int (*FcCardVisitor)(const CardRecord *card, void *user);
uint32_t fc_due_cards(FcStore *s, int32_t as_of_day, uint32_t max, FcCardVisitor cb, void *user);
uint32_t fc_deck_cards(FcStore *s, uint32_t deck_id, FcCardVisitor cb, void *user);

/* Same as fc_due_cards, restricted to one deck. Still a bucket walk
 * (cost scales with total due cards up to as_of_day, not just this
 * deck's), so it's the right call for "review this deck now" on user
 * action, not for computing a live per-deck due count on every screen
 * refresh -- DeckRecord.card_count is the O(1) figure for that. */
uint32_t fc_due_cards_in_deck(FcStore *s, uint32_t deck_id, int32_t as_of_day, uint32_t max, FcCardVisitor cb, void *user);

/* Unindexed linear scan, case-insensitive substring match over raw
 * content bytes. O(total content size); fine up to the tens-of-MB/GB
 * range on modern storage but is the one query path in this engine
 * that isn't backed by an index -- see README for the tradeoff. */
uint32_t fc_search_text(FcStore *s, const char *needle, uint32_t max, FcCardVisitor cb, void *user);

/* --- CARD_BASIC content packing --- */
uint32_t fc_pack_basic(void *buf, uint32_t buf_size, const char *front, const char *back);
void     fc_unpack_basic(const void *blob, uint32_t len,
                          const char **front, uint16_t *front_len,
                          const char **back, uint16_t *back_len);

typedef struct {
    uint32_t card_count;
    uint32_t deck_count;
    uint64_t fixed_bytes;      /* cards.dat record region, allocated */
    uint64_t blob_bytes;       /* blob.dat, allocated */
    uint64_t blob_used_bytes;  /* blob.dat, actually written */
} FcStoreStats;
void fc_store_stats(FcStore *s, FcStoreStats *out);

#endif /* FC_STORE_H */
