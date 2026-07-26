#include "app.h"
#include "ui_common.h"
#include <string.h>

#define ID_NAME_EDIT 101

static ATOM s_class = 0;

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        ui_control("STATIC", "Deck name:", 0, 16, 16, 100, 20, hwnd, 0);
        HWND edit = ui_control("EDIT", "", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL,
                                16, 38, 272, 24, hwnd, ID_NAME_EDIT);
        SendMessage(edit, EM_SETLIMITTEXT, 47, 0);

        ui_control("BUTTON", "Create", WS_TABSTOP | BS_DEFPUSHBUTTON,
                    116, 76, 84, 28, hwnd, IDOK);
        ui_control("BUTTON", "Cancel", WS_TABSTOP,
                    204, 76, 84, 28, hwnd, IDCANCEL);
        SetFocus(edit);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            char name[64];
            GetWindowTextA(GetDlgItem(hwnd, ID_NAME_EDIT), name, sizeof(name));
            if (name[0] != '\0') {
                fc_deck_create(g_app.store, name);
                DestroyWindow(hwnd);
            } else {
                MessageBoxA(hwnd, "Enter a deck name.", "Flashcards", MB_OK | MB_ICONWARNING);
            }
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

void ui_new_deck_run(void) {
    if (!s_class) {
        WNDCLASSEXA wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = wnd_proc;
        wc.hInstance = g_app.hInstance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = "FcNewDeck";
        s_class = RegisterClassExA(&wc);
    }

    HWND w = CreateWindowExA(WS_EX_DLGMODALFRAME, "FcNewDeck", "New Deck",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, 320, 148, g_app.main_hwnd, NULL, g_app.hInstance, NULL);
    ui_center_over(w, g_app.main_hwnd);
    ui_run_modal(g_app.main_hwnd, w, NULL);
}
