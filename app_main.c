#include "app.h"
#include <commctrl.h>
#include <string.h>
#include <stdio.h>

AppContext g_app;

static void get_data_dir(char *out, size_t out_size) {
    char exe_path[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, exe_path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) { snprintf(out, out_size, "flashcard_data"); return; }

    char *slash = strrchr(exe_path, '\\');
    if (!slash) slash = strrchr(exe_path, '/');
    if (slash) *slash = '\0'; else exe_path[0] = '\0';

    snprintf(out, out_size, "%s\\flashcard_data", exe_path);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance; (void)lpCmdLine; (void)nCmdShow;

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    g_app.hInstance = hInstance;
    g_app.font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");

    char data_dir[MAX_PATH + 32];
    get_data_dir(data_dir, sizeof(data_dir));

    g_app.store = fc_store_open(data_dir);
    if (!g_app.store) {
        char msg[MAX_PATH + 64];
        snprintf(msg, sizeof(msg), "Could not open flashcard data at:\n%s", data_dir);
        MessageBoxA(NULL, msg, "Flashcards", MB_OK | MB_ICONERROR);
        return 1;
    }

    ui_main_create();

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessage(g_app.main_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    fc_store_close(g_app.store);
    if (g_app.font) DeleteObject(g_app.font);
    return (int)msg.wParam;
}
