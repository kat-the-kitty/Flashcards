#include "ui_common.h"
#include "app.h"

void ui_run_modal(HWND owner, HWND popup, HACCEL accel) {
    EnableWindow(owner, FALSE);
    ShowWindow(popup, SW_SHOW);
    UpdateWindow(popup);
    SetForegroundWindow(popup);

    MSG msg;
    BOOL got;
    while (IsWindow(popup) && (got = GetMessage(&msg, NULL, 0, 0)) != 0) {
        if (got == -1) break;
        if (accel && TranslateAccelerator(popup, accel, &msg)) continue;
        if (!accel && IsDialogMessage(popup, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}

void ui_center_over(HWND w, HWND owner) {
    RECT wr;
    GetWindowRect(w, &wr);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;

    RECT or_;
    if (owner && GetWindowRect(owner, &or_)) {
        /* fallthrough, or_ already set */
    } else {
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &or_, 0);
    }
    int ox = or_.left + ((or_.right - or_.left) - ww) / 2;
    int oy = or_.top + ((or_.bottom - or_.top) - wh) / 2;

    SetWindowPos(w, NULL, ox, oy, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

void ui_apply_font(HWND w) {
    SendMessage(w, WM_SETFONT, (WPARAM)g_app.font, TRUE);
}

HWND ui_control(const char *class_name, const char *text, DWORD style,
                 int x, int y, int w, int h, HWND parent, INT_PTR id) {
    HWND hwnd = CreateWindowExA(0, class_name, text, WS_CHILD | WS_VISIBLE | style,
                                 x, y, w, h, parent, (HMENU)id, g_app.hInstance, NULL);
    if (hwnd) ui_apply_font(hwnd);
    return hwnd;
}
