#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../../novaos2/native/novaos_boot_assets.h"

#define ID_BTN_VBOX   101
#define ID_BTN_FOLDER 102
#define ID_BTN_CLOSE  103

static int g_stage = 0; /* 0 = 30s Preparing splash, 1 = Windows-style Setup screen */
static DWORD g_start_ms = 0;
static int g_spin_frame = 0;
static HWND g_btn_vbox = NULL, g_btn_folder = NULL, g_btn_close = NULL;
static uint32_t g_logo_bgra[BOOT_LOGO_W * BOOT_LOGO_H];
static uint32_t g_spin_bgra[BOOT_SPIN_W * BOOT_SPIN_H];

static void decode_logo_once(void) {
    static int inited = 0;
    if (inited) return;
    inited = 1;
    int p = 0, tot = BOOT_LOGO_W * BOOT_LOGO_H;
    size_t i = 0, n = sizeof(g_logo_rle);
    while (i + 3 < n && p < tot) {
        uint8_t cnt = g_logo_rle[i++], r = g_logo_rle[i++], g = g_logo_rle[i++], b = g_logo_rle[i++];
        uint32_t px = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (uint8_t k = 0; k < cnt && p < tot; k++, p++) g_logo_bgra[p] = px;
    }
}

static void draw_real_logo(HDC dst, int x0, int y0, int dw, int dh, uint32_t bg_rgb) {
    decode_logo_once();
    uint32_t tmp[BOOT_LOGO_W * BOOT_LOGO_H];
    uint8_t br = (uint8_t)(bg_rgb & 0xFF), bg_ = (uint8_t)((bg_rgb >> 8) & 0xFF), bb = (uint8_t)((bg_rgb >> 16) & 0xFF);
    for (int i = 0; i < BOOT_LOGO_W * BOOT_LOGO_H; i++) {
        uint32_t c = g_logo_bgra[i];
        uint8_t r = (uint8_t)((c >> 16) & 0xFF), g = (uint8_t)((c >> 8) & 0xFF), b = (uint8_t)(c & 0xFF);
        int lum = (int)r + (int)g + (int)b;
        if (lum < 24) {
            tmp[i] = ((uint32_t)br << 16) | ((uint32_t)bg_ << 8) | (uint32_t)bb;
        } else {
            tmp[i] = c;
        }
    }
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = BOOT_LOGO_W;
    bmi.bmiHeader.biHeight = -BOOT_LOGO_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dst, HALFTONE);
    StretchDIBits(dst, x0, y0, dw, dh, 0, 0, BOOT_LOGO_W, BOOT_LOGO_H, tmp, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

static void draw_real_bootspin(HDC dst, int x0, int y0, int dw, int dh, int frame_idx, uint32_t bg_rgb) {
    int fi = frame_idx % BOOT_NEW_COUNT;
    uint32_t off = g_new_spin_off[fi];
    uint32_t len = g_new_spin_len[fi];
    const uint8_t *src = g_new_spin_rle + off;
    uint8_t br = (uint8_t)(bg_rgb & 0xFF), bg_ = (uint8_t)((bg_rgb >> 8) & 0xFF), bb = (uint8_t)((bg_rgb >> 16) & 0xFF);
    int p = 0, tot = BOOT_SPIN_W * BOOT_SPIN_H;
    uint32_t idx = 0;
    while (idx + 1 < len && p < tot) {
        uint8_t cnt = src[idx++], a = src[idx++];
        for (uint8_t k = 0; k < cnt && p < tot; k++, p++) {
            uint8_t r = (uint8_t)(((255 * a) + (br * (255 - a))) / 255);
            uint8_t g = (uint8_t)(((255 * a) + (bg_ * (255 - a))) / 255);
            uint8_t b = (uint8_t)(((255 * a) + (bb * (255 - a))) / 255);
            g_spin_bgra[p] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
    while (p < tot) g_spin_bgra[p++] = ((uint32_t)br << 16) | ((uint32_t)bg_ << 8) | (uint32_t)bb;
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = BOOT_SPIN_W;
    bmi.bmiHeader.biHeight = -BOOT_SPIN_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dst, HALFTONE);
    StretchDIBits(dst, x0, y0, dw, dh, 0, 0, BOOT_SPIN_W, BOOT_SPIN_H, g_spin_bgra, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_start_ms = GetTickCount();
        SetTimer(hwnd, 1, 16, NULL); /* ~60 FPS bootspin */
        g_btn_vbox = CreateWindowA("BUTTON", "Launch in VirtualBox",
            WS_CHILD | BS_DEFPUSHBUTTON, 40, 314, 170, 36, hwnd, (HMENU)ID_BTN_VBOX, NULL, NULL);
        g_btn_folder = CreateWindowA("BUTTON", "Open ISO Folder",
            WS_CHILD | BS_PUSHBUTTON, 224, 314, 140, 36, hwnd, (HMENU)ID_BTN_FOLDER, NULL, NULL);
        g_btn_close = CreateWindowA("BUTTON", "Close",
            WS_CHILD | BS_PUSHBUTTON, 500, 314, 90, 36, hwnd, (HMENU)ID_BTN_CLOSE, NULL, NULL);
        return 0;

    case WM_TIMER:
        g_spin_frame = (g_spin_frame + 1) % BOOT_NEW_COUNT;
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

        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP oldb = (HBITMAP)SelectObject(mem, bmp);

        uint32_t win_blue = RGB(0, 78, 152);
        uint32_t hdr_blue = RGB(12, 34, 72);

        HBRUSH bg = CreateSolidBrush(win_blue);
        FillRect(mem, &rc, bg);
        DeleteObject(bg);
        SetBkMode(mem, TRANSPARENT);
        SetTextColor(mem, RGB(255, 255, 255));

        if (g_stage == 0) {
            /* 30-second Windows Setup "Preparing..." stage with real Nova OS logo + real bootspin */
            HFONT fSub = CreateFontA(18, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT oldf = (HFONT)SelectObject(mem, fSub);

            draw_real_logo(mem, (rc.right - 104) / 2, 56, 104, 104, win_blue);
            draw_real_bootspin(mem, (rc.right - 76) / 2, 178, 76, 76, g_spin_frame, win_blue);

            DWORD el = (GetTickCount() - g_start_ms) / 1000U;
            if (el > 30U) el = 30U;
            char ptxt[64];
            snprintf(ptxt, sizeof(ptxt), "Getting a few things ready... (%lu%%)", (unsigned long)((el * 100U) / 30U));
            SetTextColor(mem, RGB(220, 236, 255));
            TextOutA(mem, 195, 272, ptxt, (int)strlen(ptxt));

            SelectObject(mem, oldf);
            DeleteObject(fSub);
        } else {
            /* Windows Setup style card + Real Nova OS Full Logo + "2.00" + Real spinning bootspin */
            RECT card = { 28, 24, rc.right - 28, rc.bottom - 70 };
            HBRUSH cbr = CreateSolidBrush(RGB(255, 255, 255));
            FillRect(mem, &card, cbr);
            DeleteObject(cbr);

            RECT hdr = { 28, 24, rc.right - 28, 128 };
            HBRUSH hbr = CreateSolidBrush(hdr_blue);
            FillRect(mem, &hdr, hbr);
            DeleteObject(hbr);

            draw_real_logo(mem, 44, 34, 84, 84, hdr_blue);

            HFONT fLogo = CreateFontA(34, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fVer  = CreateFontA(34, 0, 0, 0, FW_LIGHT, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fBody = CreateFontA(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT oldf = (HFONT)SelectObject(mem, fLogo);

            SetTextColor(mem, RGB(255, 255, 255));
            TextOutA(mem, 140, 56, "Nova OS", 7);

            SelectObject(mem, fVer);
            SetTextColor(mem, RGB(56, 189, 248));
            TextOutA(mem, 280, 56, "2.00", 4);

            /* Our exact Nova OS bootspin spinning next to 2.00 */
            draw_real_bootspin(mem, rc.right - 114, 38, 76, 76, g_spin_frame, hdr_blue);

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
