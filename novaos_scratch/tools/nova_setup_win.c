#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define ID_BTN_VBOX   101
#define ID_BTN_FOLDER 102
#define ID_BTN_CLOSE  103

static int g_stage = 0; /* 0 = 30s Preparing splash, 1 = Windows-style Setup screen */
static DWORD g_start_ms = 0;
static float g_spin_ang = 0.0f;
static HWND g_btn_vbox = NULL, g_btn_folder = NULL, g_btn_close = NULL;

static void draw_spinner(HDC hdc, int cx, int cy, int r, float ang) {
    for (int i = 0; i < 8; i++) {
        float a = ang - i * 0.45f;
        int dx = (int)(cosf(a) * r);
        int dy = (int)(sinf(a) * r);
        int dot = (i == 0) ? 5 : ((i < 3) ? 4 : 3);
        int bright = 255 - i * 24;
        if (bright < 70) bright = 70;
        HBRUSH br = CreateSolidBrush(RGB(bright, bright, 255));
        HBRUSH old = (HBRUSH)SelectObject(hdc, br);
        HPEN pn = CreatePen(PS_NULL, 0, 0);
        HPEN oldp = (HPEN)SelectObject(hdc, pn);
        Ellipse(hdc, cx + dx - dot, cy + dy - dot, cx + dx + dot, cy + dy + dot);
        SelectObject(hdc, old);
        SelectObject(hdc, oldp);
        DeleteObject(br);
        DeleteObject(pn);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_start_ms = GetTickCount();
        SetTimer(hwnd, 1, 16, NULL); /* 60 FPS spinner */
        g_btn_vbox = CreateWindowA("BUTTON", "Launch in VirtualBox",
            WS_CHILD | BS_DEFPUSHBUTTON, 40, 310, 170, 36, hwnd, (HMENU)ID_BTN_VBOX, NULL, NULL);
        g_btn_folder = CreateWindowA("BUTTON", "Open ISO Folder",
            WS_CHILD | BS_PUSHBUTTON, 224, 310, 140, 36, hwnd, (HMENU)ID_BTN_FOLDER, NULL, NULL);
        g_btn_close = CreateWindowA("BUTTON", "Close",
            WS_CHILD | BS_PUSHBUTTON, 500, 310, 90, 36, hwnd, (HMENU)ID_BTN_CLOSE, NULL, NULL);
        return 0;

    case WM_TIMER:
        g_spin_ang += 0.14f;
        if (g_stage == 0 && (GetTickCount() - g_start_ms) >= 30000U) {
            g_stage = 1;
            ShowWindow(g_btn_vbox, SW_SHOW);
            ShowWindow(g_btn_folder, SW_SHOW);
            ShowWindow(g_btn_close, SW_SHOW);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wp) == ID_BTN_VBOX) {
            if (GetFileAttributesA("C:\\Program Files\\Oracle\\VirtualBox\\VirtualBox.exe") != INVALID_FILE_ATTRIBUTES) {
                ShellExecuteA(NULL, "open", "C:\\Program Files\\Oracle\\VirtualBox\\VirtualBox.exe", NULL, NULL, SW_SHOWNORMAL);
            } else {
                MessageBoxA(hwnd, "VirtualBox not found. Flash the Nova OS 2.00 .iso to USB with Rufus.", "Nova OS 2.00 Setup", MB_OK | MB_ICONINFORMATION);
            }
        } else if (LOWORD(wp) == ID_BTN_FOLDER) {
            char dir[MAX_PATH] = {0};
            GetModuleFileNameA(NULL, dir, sizeof(dir));
            char *sl = strrchr(dir, '\\');
            if (sl) *sl = '\0';
            ShellExecuteA(NULL, "open", dir, NULL, NULL, SW_SHOWNORMAL);
        } else if (LOWORD(wp) == ID_BTN_CLOSE) {
            PostQuitMessage(0);
        }
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);

        /* Double-buffer to avoid flicker */
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldb = (HBITMAP)SelectObject(mem, bmp);

        /* Windows Setup royal blue background */
        HBRUSH bg = CreateSolidBrush(RGB(0, 78, 152));
        FillRect(mem, &rc, bg);
        DeleteObject(bg);

        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(255, 255, 255));

        if (g_stage == 0) {
            /* 30-second Windows Setup "Preparing..." stage */
            HFONT fBig = CreateFontA(28, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fSub = CreateFontA(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT oldf = (HFONT)SelectObject(mem, fBig);

            TextOutA(mem, 165, 130, "Nova OS 2.00 Setup", 18);
            draw_spinner(mem, 315, 210, 22, g_spin_ang);

            DWORD el = (GetTickCount() - g_start_ms) / 1000U;
            if (el > 30U) el = 30U;
            char ptxt[64];
            snprintf(ptxt, sizeof(ptxt), "Getting a few things ready... (%lu%%)", (unsigned long)((el * 100U) / 30U));
            SelectObject(mem, fSub);
            SetTextColor(mem, RGB(210, 232, 255));
            TextOutA(mem, 200, 256, ptxt, (int)strlen(ptxt));

            SelectObject(mem, oldf);
            DeleteObject(fBig);
            DeleteObject(fSub);
        } else {
            /* Windows Setup style card + Nova OS Full Logo + "2.00" + new spinning ring */
            RECT card = { 28, 24, rc.right - 28, rc.bottom - 70 };
            HBRUSH cbr = CreateSolidBrush(RGB(255, 255, 255));
            FillRect(mem, &card, cbr);
            DeleteObject(cbr);

            /* Top blue brand strip inside card */
            RECT hdr = { 28, 24, rc.right - 28, 128 };
            HBRUSH hbr = CreateSolidBrush(RGB(12, 34, 72));
            FillRect(mem, &hdr, hbr);
            DeleteObject(hbr);

            /* Nova OS Full Logo emblem + "Nova OS" + "2.00" right next to it */
            HBRUSH emb = CreateSolidBrush(RGB(56, 189, 248));
            HBRUSH olde = (HBRUSH)SelectObject(mem, emb);
            RoundRect(mem, 48, 46, 108, 106, 14, 14);
            SelectObject(mem, olde);
            DeleteObject(emb);

            HFONT fLogo = CreateFontA(34, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fVer  = CreateFontA(34, 0, 0, 0, FW_LIGHT, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fBody = CreateFontA(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT oldf = (HFONT)SelectObject(mem, fLogo);

            SetTextColor(mem, RGB(255, 255, 255));
            TextOutA(mem, 66, 58, "N", 1);
            TextOutA(mem, 124, 56, "Nova OS", 7);

            SelectObject(mem, fVer);
            SetTextColor(mem, RGB(56, 189, 248));
            TextOutA(mem, 264, 56, "2.00", 4);

            /* New spinning spinner next to 2.00 */
            draw_spinner(mem, rc.right - 74, 76, 18, g_spin_ang);

            /* Setup body text */
            SelectObject(mem, fBody);
            SetTextColor(mem, RGB(15, 23, 42));
            TextOutA(mem, 52, 154, "Install Nova OS 2.00 Plasma (64-bit & 32-bit Bare-Metal)", 56);
            SetTextColor(mem, RGB(71, 85, 105));
            TextOutA(mem, 52, 186, "- 100% Bare-Metal x86_64 / x86 kernel (Zero Linux)", 50);
            TextOutA(mem, 52, 212, "- Intel HD Audio + HP 15-fd0xxx 2024 support, BearSSL & Chrome", 62);
            TextOutA(mem, 52, 238, "- Ready to launch in VirtualBox or flash to USB", 47);

            SelectObject(mem, oldf);
            DeleteObject(fLogo);
            DeleteObject(fVer);
            DeleteObject(fBody);
        }

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldb);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd;
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "NovaSetup200";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, "NovaSetup200", "Nova OS 2.00 Setup",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 400, NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
