#include "scheduler.h"

#define EASE_MIN        1300u  /* 1.3, SM-2's floor */
#define EASE_DEFAULT    2500u  /* 2.5 */
#define EASE_STEP_HARD   150u
#define EASE_STEP_AGAIN  200u
#define EASE_STEP_EASY   150u
#define LEECH_THRESHOLD    8u  /* lapses before auto-flagging as a leech */

static uint16_t clamp_u16(long v, long lo, long hi) {
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return (uint16_t)v;
}

SchedulingState fc_schedule_next(SchedulingState s, ReviewGrade grade) {
    SchedulingState n = s;
    if (n.ease_factor == 0) n.ease_factor = EASE_DEFAULT;

    if (grade == GRADE_AGAIN) {
        n.repetitions = 0;
        n.lapses = (uint16_t)(s.lapses + 1);
        n.interval_days = 1;
        n.ease_factor = clamp_u16((long)s.ease_factor - EASE_STEP_AGAIN, EASE_MIN, 65535);
        if (n.lapses >= LEECH_THRESHOLD) n.flags = (uint8_t)(n.flags | FLAG_LEECH);
        return n;
    }

    /* HARD/GOOD/EASY all advance the card. */
    n.repetitions = (uint16_t)(s.repetitions + 1);

    if (grade == GRADE_HARD) {
        n.ease_factor = clamp_u16((long)s.ease_factor - EASE_STEP_HARD, EASE_MIN, 65535);
    } else if (grade == GRADE_EASY) {
        n.ease_factor = clamp_u16((long)s.ease_factor + EASE_STEP_EASY, EASE_MIN, 65535);
    }
    /* GOOD leaves ease factor unchanged. */

    if (n.repetitions == 1) {
        n.interval_days = (grade == GRADE_HARD) ? 1 : (grade == GRADE_EASY ? 4 : 1);
    } else if (n.repetitions == 2) {
        n.interval_days = (grade == GRADE_HARD) ? 3 : (grade == GRADE_EASY ? 10 : 6);
    } else {
        double mult = n.ease_factor / 1000.0;
        if (grade == GRADE_HARD) mult = 1.2;          /* dampened growth */
        else if (grade == GRADE_EASY) mult *= 1.3;     /* SM-2 "easy bonus" */
        long next = (long)(s.interval_days * mult + 0.5);
        if (next < 1) next = 1;
        n.interval_days = clamp_u16(next, 1, 65535);
    }

    return n;
}
