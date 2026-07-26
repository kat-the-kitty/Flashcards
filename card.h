#ifndef FC_CARD_H
#define FC_CARD_H

#include <stdint.h>

/* Card content/behavior type. The storage layer treats content as an
 * opaque length-prefixed blob; card_type tells a parser how to read it.
 * Only CARD_BASIC's blob layout (fc_pack_basic/fc_unpack_basic) is
 * implemented end to end in this build. The others are reserved here so
 * the on-disk format and the switch points in calling code don't need to
 * change shape when they're added. */
typedef enum {
    CARD_BASIC           = 0,  /* front/back text pair */
    CARD_BASIC_REVERSED  = 1,  /* front/back pair, scheduler also drills back->front */
    CARD_CLOZE           = 2,  /* text with {{c1::...}} style deletions */
    CARD_IMAGE_OCCLUSION = 3,  /* image ref + masked regions */
    CARD_MULTIPLE_CHOICE = 4,  /* prompt + options + correct index */
} CardType;

typedef enum {
    FLAG_SUSPENDED = 1u << 0,  /* excluded from due queue */
    FLAG_MARKED    = 1u << 1,  /* user-starred */
    FLAG_LEECH     = 1u << 2,  /* auto-set after repeated lapses */
} CardFlags;

/* Anki-style four-button grading. */
typedef enum {
    GRADE_AGAIN = 0,
    GRADE_HARD  = 1,
    GRADE_GOOD  = 2,
    GRADE_EASY  = 3,
} ReviewGrade;

/* Fixed-size, cache-line-aligned record. One card = one slot = one
 * direct-indexed array access, no tree/hash walk on the hot path.
 * All list linkage is by slot index (not pointer) so the array can be
 * grown/remapped without invalidating anything stored on disk. */
#pragma pack(push, 1)
typedef struct CardRecord {
    uint32_t id;             /* == this record's slot index; 0 is reserved/unused */
    uint32_t deck_id;
    uint64_t content_offset; /* byte offset into blob store */
    uint32_t content_length; /* bytes of packed content */
    int32_t  due_day;        /* days since the store's epoch; index into due bucket table */
    uint32_t next_in_deck;   /* intrusive doubly-linked list, 0 = none. Also doubles as the
                                 free-list "next" pointer while this slot is deleted/unused. */
    uint32_t prev_in_deck;
    uint32_t next_in_due;    /* intrusive doubly-linked list within due_day's bucket */
    uint32_t prev_in_due;
    uint16_t interval_days;
    uint16_t ease_factor;    /* fixed point x1000, e.g. 2500 == 2.5 */
    uint16_t repetitions;
    uint16_t lapses;
    uint8_t  card_type;      /* CardType */
    uint8_t  flags;          /* CardFlags; bit 7 reserved for internal free-slot marker */
    uint32_t created_day;
    uint8_t  _reserved[10];  /* future fields; on-disk format stays stable */
} CardRecord;
#pragma pack(pop)
_Static_assert(sizeof(CardRecord) == 64, "CardRecord must stay exactly one cache line");

#pragma pack(push, 1)
typedef struct DeckRecord {
    uint32_t id;
    uint32_t card_count;
    uint32_t head_card;      /* intrusive list head, 0 = empty */
    uint32_t tail_card;
    char     name[48];       /* not guaranteed null-terminated if 48 chars exactly */
} DeckRecord;
#pragma pack(pop)
_Static_assert(sizeof(DeckRecord) == 64, "DeckRecord must stay exactly one cache line");

#endif /* FC_CARD_H */
