#ifndef FC_UI_COMMON_H
#define FC_UI_COMMON_H

#include <windows.h>

/* Runs a modal-ish loop for a popup window owned by `owner`: disables
 * the owner, pumps messages until `popup` is destroyed, re-enables the
 * owner. If `accel` is non-NULL, TranslateAccelerator is used (for
 * windows like Review that want global single-key shortcuts regardless
 * of which child has focus); otherwise IsDialogMessage is used (for
 * windows with text-entry controls, so Tab/Enter navigate normally). */
void ui_run_modal(HWND owner, HWND popup, HACCEL accel);

/* Centers `w` over `owner` (or the work area, if owner is NULL). Call
 * after the window is created but before ShowWindow. */
void ui_center_over(HWND w, HWND owner);

/* Applies g_app.font to w via WM_SETFONT. Convenience so every control
 * creation site isn't a 2-line dance. */
void ui_apply_font(HWND w);

/* CreateWindowEx wrapper: creates the control and applies the shared
 * font in one call. class_name is a raw Win32 control class ("EDIT",
 * "BUTTON", "STATIC", WC_LISTVIEW, ...). */
HWND ui_control(const char *class_name, const char *text, DWORD style,
                 int x, int y, int w, int h, HWND parent, INT_PTR id);

#endif /* FC_UI_COMMON_H */
