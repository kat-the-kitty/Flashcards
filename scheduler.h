#ifndef FC_SCHEDULER_H
#define FC_SCHEDULER_H

#include <stdint.h>
#include "card.h"

typedef struct {
    uint16_t interval_days;
    uint16_t ease_factor;   /* fixed point x1000 */
    uint16_t repetitions;
    uint16_t lapses;
    uint8_t  flags;         /* CardFlags subset: may gain FLAG_LEECH */
} SchedulingState;

/* Pure function: current state + grade -> next state. No I/O, no
 * knowledge of the storage engine, so it can be unit-tested and swapped
 * on its own. SM-2 derived (ease factor + growing interval); not a
 * byte-for-byte clone of any particular commercial app's curve. */
SchedulingState fc_schedule_next(SchedulingState current, ReviewGrade grade);

#endif /* FC_SCHEDULER_H */
