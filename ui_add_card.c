#include "app.h"
#include "ui_common.h"
#include <string.h>
#include <stdio.h>

#define ID_DECK_COMBO 201
#define ID_FRONT_EDIT 202
#define ID_BACK_EDIT  203
#define ID_STATUS     204
#define ID_ADD        205

static ATOM s_class = 0;

static int populate_deck_combo_cb(const DeckRecord *d, void *user) {
    HWND combo = (HWND)user;
    int idx = (int)SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)d->name);
    SendMessageA(combo, CB_SETITEMDATA, idx, (LPARAM)d->id);
    return 0;
}

static void select_deck_in_combo(HWND combo, uint32_t deck_id) {
    int count = (int)SendMessageA(combo, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < count; i++) {
        if ((uint32_t)SendMessageA(combo, CB_GETITEMDATA, i, 0) == deck_id) {
            SendMessageA(combo, CB_SETCURSEL, i, 0);
            return;
        }
    }
    if (count > 0) SendMessageA(combo, CB_SETCURSEL, 0, 0);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        ui_control("STATIC", "Deck:", 0, 16, 16, 60, 20, hwnd, 0);
        HWND combo = ui_control("COMBOBOX", "", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                 80, 12, 300, 200, hwnd, ID_DECK_COMBO);
        fc_deck_list(g_app.store, populate_deck_combo_cb, combo);

        ui_control("STATIC", "Front:", 0, 16, 50, 100, 18, hwnd, 0);
        ui_control("EDIT", "", WS_BORDER | WS_TABSTOP | WS_VSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                    16, 70, 364, 90, hwnd, ID_FRONT_EDIT);

        ui_control("STATIC", "Back:", 0, 16, 168, 100, 18, hwnd, 0);
        ui_control("EDIT", "", WS_BORDER | WS_TABSTOP | WS_VSCROLL |
                    ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                    16, 188, 364, 90, hwnd, ID_BACK_EDIT);

        ui_control("STATIC", "", 0, 16, 288, 260, 20, hwnd, ID_STATUS);
        ui_control("BUTTON", "Add", WS_TABSTOP | BS_DEFPUSHBUTTON,
                    204, 316, 84, 28, hwnd, ID_ADD);
        ui_control("BUTTON", "Done", WS_TABSTOP,
                    296, 316, 84, 28, hwnd, IDCANCEL);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_ADD) {
            HWND combo = GetDlgItem(hwnd, ID_DECK_COMBO);
            int sel = (int)SendMessageA(combo, CB_GETCURSEL, 0, 0);
            if (sel < 0) {
                MessageBoxA(hwnd, "Create a deck first.", "Flashcards", MB_OK | MB_ICONWARNING);
                return 0;
            }
            uint32_t deck_id = (uint32_t)SendMessageA(combo, CB_GETITEMDATA, sel, 0);

            HWND front_ctl = GetDlgItem(hwnd, ID_FRONT_EDIT);
            HWND back_ctl  = GetDlgItem(hwnd, ID_BACK_EDIT);
            char front[2048], back[2048];
            GetWindowTextA(front_ctl, front, sizeof(front));
            GetWindowTextA(back_ctl, back, sizeof(back));

            if (front[0] == '\0' || back[0] == '\0') {
                MessageBoxA(hwnd, "Fill in both front and back.", "Flashcards", MB_OK | MB_ICONWARNING);
                return 0;
            }

            char packed[4096];
            uint32_t plen = fc_pack_basic(packed, sizeof(packed), front, back);
            if (plen == 0 || fc_card_add(g_app.store, deck_id, CARD_BASIC, packed, plen) == 0) {
                MessageBoxA(hwnd, "Could not add card.", "Flashcards", MB_OK | MB_ICONERROR);
                return 0;
            }

            SetWindowTextA(front_ctl, "");
            SetWindowTextA(back_ctl, "");
            SetWindowTextA(GetDlgItem(hwnd, ID_STATUS), "Card added.");
            SetFocus(front_ctl);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

void ui_add_card_run(uint32_t preselected_deck_id) {
    if (fc_deck_list(g_app.store, NULL, NULL) == 0) {
        MessageBoxA(g_app.main_hwnd, "Create a deck first.", "Flashcards", MB_OK | MB_ICONINFORMATION);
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
        wc.lpszClassName = "FcAddCard";
        s_class = RegisterClassExA(&wc);
    }

    HWND w = CreateWindowExA(WS_EX_DLGMODALFRAME, "FcAddCard", "Add Card",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, 400, 388, g_app.main_hwnd, NULL, g_app.hInstance, NULL);
    select_deck_in_combo(GetDlgItem(w, ID_DECK_COMBO), preselected_deck_id);
    ui_center_over(w, g_app.main_hwnd);
    SetFocus(GetDlgItem(w, ID_FRONT_EDIT));
    ui_run_modal(g_app.main_hwnd, w, NULL);
}
