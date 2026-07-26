#include "app.h"
#include "ui_common.h"
#include <commctrl.h>
#include <stdio.h>
#include <string.h>

#define ID_DUE_LABEL     401
#define ID_DECK_LIST     402
#define ID_NEW_DECK      403
#define ID_ADD_CARD      404
#define ID_REVIEW_DECK   405
#define ID_REVIEW_DUE    406

static ATOM s_class = 0;

static int add_deck_row_cb(const DeckRecord *d, void *user) {
    HWND list = (HWND)user;
    int idx = ListView_GetItemCount(list);

    LVITEMA item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = idx;
    item.pszText = (LPSTR)d->name;
    item.lParam = (LPARAM)d->id;
    ListView_InsertItem(list, &item);

    char count_str[16];
    snprintf(count_str, sizeof(count_str), "%u", d->card_count);
    ListView_SetItemText(list, idx, 1, count_str);
    return 0;
}

static uint32_t selected_deck_id(HWND list) {
    int sel = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (sel < 0) return 0;
    LVITEMA item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_PARAM;
    item.iItem = sel;
    ListView_GetItem(list, &item);
    return (uint32_t)item.lParam;
}

static void refresh_all(HWND hwnd) {
    HWND list = GetDlgItem(hwnd, ID_DECK_LIST);
    ListView_DeleteAllItems(list);
    fc_deck_list(g_app.store, add_deck_row_cb, list);

    uint32_t due = fc_due_cards(g_app.store, fc_store_today(g_app.store), 0xFFFFFFFFu, NULL, NULL);
    char label[64];
    snprintf(label, sizeof(label), "%u cards due today", due);
    SetWindowTextA(GetDlgItem(hwnd, ID_DUE_LABEL), label);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_app.main_hwnd = hwnd;

        ui_control("STATIC", "", 0, 16, 14, 320, 20, hwnd, ID_DUE_LABEL);

        HWND list = CreateWindowExA(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL,
                                     16, 40, 408, 210, hwnd, (HMENU)(INT_PTR)ID_DECK_LIST, g_app.hInstance, NULL);
        ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        ui_apply_font(list);

        LVCOLUMNA col;
        memset(&col, 0, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.cx = 280; col.pszText = (LPSTR)"Deck";
        ListView_InsertColumn(list, 0, &col);
        col.cx = 110; col.pszText = (LPSTR)"Cards";
        ListView_InsertColumn(list, 1, &col);

        ui_control("BUTTON", "New Deck", WS_TABSTOP, 16, 266, 110, 30, hwnd, ID_NEW_DECK);
        ui_control("BUTTON", "Add Card", WS_TABSTOP, 134, 266, 110, 30, hwnd, ID_ADD_CARD);
        ui_control("BUTTON", "Review Selected Deck", WS_TABSTOP, 16, 306, 208, 32, hwnd, ID_REVIEW_DECK);
        ui_control("BUTTON", "Review All Due", WS_TABSTOP | BS_DEFPUSHBUTTON, 232, 306, 192, 32, hwnd, ID_REVIEW_DUE);

        refresh_all(hwnd);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_NEW_DECK:
            ui_new_deck_run();
            refresh_all(hwnd);
            return 0;
        case ID_ADD_CARD:
            ui_add_card_run(selected_deck_id(GetDlgItem(hwnd, ID_DECK_LIST)));
            refresh_all(hwnd);
            return 0;
        case ID_REVIEW_DECK: {
            uint32_t id = selected_deck_id(GetDlgItem(hwnd, ID_DECK_LIST));
            if (id == 0) {
                MessageBoxA(hwnd, "Select a deck first.", "Flashcards", MB_OK | MB_ICONINFORMATION);
            } else {
                ui_review_run(id);
            }
            refresh_all(hwnd);
            return 0;
        }
        case ID_REVIEW_DUE:
            ui_review_run(0);
            refresh_all(hwnd);
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

HWND ui_main_create(void) {
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = g_app.hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "FcMain";
    s_class = RegisterClassExA(&wc);

    HWND w = CreateWindowExA(0, "FcMain", "Flashcards",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              CW_USEDEFAULT, CW_USEDEFAULT, 456, 420,
                              NULL, NULL, g_app.hInstance, NULL);
    ShowWindow(w, SW_SHOW);
    UpdateWindow(w);
    return w;
}
