#include "app.h"
#include "ui_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define ID_PROGRESS     301
#define ID_FRONT_EDIT   302
#define ID_ANSWER_LABEL 303
#define ID_BACK_EDIT    304
#define ID_SHOW_ANSWER  305
#define ID_GRADE_AGAIN  306
#define ID_GRADE_HARD   307
#define ID_GRADE_GOOD   308
#define ID_GRADE_EASY   309
#define ID_END_SESSION  310

typedef struct {
    uint32_t ids[REVIEW_SESSION_CAP];
    uint32_t count;
    uint32_t index;
    int      revealed;
} ReviewSession;

static ATOM s_class = 0;

static int collect_due_cb(const CardRecord *c, void *user) {
    ReviewSession *sess = (ReviewSession *)user;
    if (sess->count < REVIEW_SESSION_CAP) sess->ids[sess->count++] = c->id;
    return sess->count >= REVIEW_SESSION_CAP;
}

/* Copies a length-prefixed (non-null-terminated) blob slice into a
 * fresh null-terminated buffer sized exactly for it. Caller frees. */
static char *dup_text(const char *data, uint16_t len) {
    char *buf = (char *)malloc((size_t)len + 1);
    if (!buf) return NULL;
    memcpy(buf, data, len);
    buf[len] = '\0';
    return buf;
}

static void show_grade_buttons(HWND hwnd, int show) {
    int cmd = show ? SW_SHOW : SW_HIDE;
    ShowWindow(GetDlgItem(hwnd, ID_GRADE_AGAIN), cmd);
    ShowWindow(GetDlgItem(hwnd, ID_GRADE_HARD), cmd);
    ShowWindow(GetDlgItem(hwnd, ID_GRADE_GOOD), cmd);
    ShowWindow(GetDlgItem(hwnd, ID_GRADE_EASY), cmd);
    ShowWindow(GetDlgItem(hwnd, ID_SHOW_ANSWER), show ? SW_HIDE : SW_SHOW);
}

static void show_current_card(HWND hwnd, ReviewSession *sess) {
    char progress[48];
    snprintf(progress, sizeof(progress), "%u of %u due", sess->index + 1, sess->count);
    SetWindowTextA(GetDlgItem(hwnd, ID_PROGRESS), progress);

    const void *data; uint32_t len;
    if (fc_card_get_content(g_app.store, sess->ids[sess->index], &data, &len) == 0) {
        const char *front, *back; uint16_t flen, blen;
        fc_unpack_basic(data, len, &front, &flen, &back, &blen);
        char *f = dup_text(front, flen);
        if (f) { SetWindowTextA(GetDlgItem(hwnd, ID_FRONT_EDIT), f); free(f); }
    }
    SetWindowTextA(GetDlgItem(hwnd, ID_BACK_EDIT), "");
    sess->revealed = 0;
    show_grade_buttons(hwnd, 0);
}

static void reveal_answer(HWND hwnd, ReviewSession *sess) {
    if (sess->revealed) return;
    const void *data; uint32_t len;
    if (fc_card_get_content(g_app.store, sess->ids[sess->index], &data, &len) == 0) {
        const char *front, *back; uint16_t flen, blen;
        fc_unpack_basic(data, len, &front, &flen, &back, &blen);
        char *b = dup_text(back, blen);
        if (b) { SetWindowTextA(GetDlgItem(hwnd, ID_BACK_EDIT), b); free(b); }
    }
    sess->revealed = 1;
    show_grade_buttons(hwnd, 1);
}

static void grade_and_advance(HWND hwnd, ReviewSession *sess, ReviewGrade grade) {
    if (!sess->revealed) return;
    fc_card_review(g_app.store, sess->ids[sess->index], grade);
    sess->index++;
    if (sess->index >= sess->count) {
        MessageBoxA(hwnd, "Session complete.", "Flashcards", MB_OK | MB_ICONINFORMATION);
        DestroyWindow(hwnd);
        return;
    }
    show_current_card(hwnd, sess);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA *cs = (CREATESTRUCTA *)lp;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);

        ui_control("STATIC", "", 0, 16, 12, 300, 20, hwnd, ID_PROGRESS);
        ui_control("EDIT", "", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                    16, 40, 408, 130, hwnd, ID_FRONT_EDIT);
        ui_control("STATIC", "Answer:", 0, 16, 180, 100, 18, hwnd, ID_ANSWER_LABEL);
        ui_control("EDIT", "", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                    16, 200, 408, 130, hwnd, ID_BACK_EDIT);

        ui_control("BUTTON", "Show Answer (space)", WS_TABSTOP | BS_DEFPUSHBUTTON,
                    136, 344, 168, 30, hwnd, ID_SHOW_ANSWER);

        ui_control("BUTTON", "Again (1)", WS_TABSTOP, 16,  344, 96, 30, hwnd, ID_GRADE_AGAIN);
        ui_control("BUTTON", "Hard (2)",  WS_TABSTOP, 120, 344, 96, 30, hwnd, ID_GRADE_HARD);
        ui_control("BUTTON", "Good (3)",  WS_TABSTOP, 224, 344, 96, 30, hwnd, ID_GRADE_GOOD);
        ui_control("BUTTON", "Easy (4)",  WS_TABSTOP, 328, 344, 96, 30, hwnd, ID_GRADE_EASY);

        ui_control("BUTTON", "End Session (esc)", WS_TABSTOP, 16, 384, 150, 26, hwnd, ID_END_SESSION);

        show_current_card(hwnd, (ReviewSession *)cs->lpCreateParams);
        return 0;
    }
    case WM_COMMAND: {
        ReviewSession *sess = (ReviewSession *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
        switch (LOWORD(wp)) {
        case ID_SHOW_ANSWER: reveal_answer(hwnd, sess); return 0;
        case ID_GRADE_AGAIN: grade_and_advance(hwnd, sess, GRADE_AGAIN); return 0;
        case ID_GRADE_HARD:  grade_and_advance(hwnd, sess, GRADE_HARD);  return 0;
        case ID_GRADE_GOOD:  grade_and_advance(hwnd, sess, GRADE_GOOD);  return 0;
        case ID_GRADE_EASY:  grade_and_advance(hwnd, sess, GRADE_EASY);  return 0;
        case ID_END_SESSION: DestroyWindow(hwnd); return 0;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

void ui_review_run(uint32_t deck_id) {
    ReviewSession sess;
    memset(&sess, 0, sizeof(sess));

    int32_t today = fc_store_today(g_app.store);
    if (deck_id == 0) {
        fc_due_cards(g_app.store, today, REVIEW_SESSION_CAP, collect_due_cb, &sess);
    } else {
        fc_due_cards_in_deck(g_app.store, deck_id, today, REVIEW_SESSION_CAP, collect_due_cb, &sess);
    }
    if (sess.count == 0) {
        MessageBoxA(g_app.main_hwnd, "Nothing due right now.", "Flashcards", MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (!s_class) {
        WNDCLASSEXA wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = g_app.hInstance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = "FcReview";
        s_class = RegisterClassExA(&wc);
    }

    HWND w = CreateWindowExA(WS_EX_DLGMODALFRAME, "FcReview", "Review",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, 456, 458, g_app.main_hwnd, NULL, g_app.hInstance, &sess);
    ui_center_over(w, g_app.main_hwnd);

    ACCEL accels[] = {
        { FVIRTKEY,           VK_SPACE,  ID_SHOW_ANSWER },
        { FVIRTKEY,           '1',       ID_GRADE_AGAIN },
        { FVIRTKEY,           '2',       ID_GRADE_HARD  },
        { FVIRTKEY,           '3',       ID_GRADE_GOOD  },
        { FVIRTKEY,           '4',       ID_GRADE_EASY  },
        { FVIRTKEY,           VK_ESCAPE, ID_END_SESSION },
    };
    HACCEL accel = CreateAcceleratorTable(accels, sizeof(accels) / sizeof(accels[0]));

    ui_run_modal(g_app.main_hwnd, w, accel);

    DestroyAcceleratorTable(accel);
}
