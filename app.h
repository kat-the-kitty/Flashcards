#ifndef FC_APP_H
#define FC_APP_H

#include <windows.h>
#include "store.h"

/* How many due cards a single "Review" click loads into a session. Real
 * SRS apps cap this too (Anki's daily limits are the same idea) -- you
 * don't want to build a UI list of a million due-card ids for one
 * sitting. */
#define REVIEW_SESSION_CAP 200u

typedef struct {
    FcStore  *store;
    HINSTANCE hInstance;
    HWND      main_hwnd;
    HFONT     font;      /* shared UI font, WM_SETFONT'd onto every control */
} AppContext;

extern AppContext g_app;

/* Registers window classes and creates+shows the main (deck list)
 * window. Called once from WinMain. */
HWND ui_main_create(void);

/* Each of these registers its window class on first call, creates a
 * popup owned by g_app.main_hwnd, and runs a modal loop until the user
 * closes it -- i.e. these don't return until the popup is gone. Safe to
 * call repeatedly (e.g. "Add Card" clicked again). */
void ui_new_deck_run(void);
void ui_add_card_run(uint32_t preselected_deck_id);
void ui_review_run(uint32_t deck_id /* 0 = review due across all decks */);

#endif /* FC_APP_H */
