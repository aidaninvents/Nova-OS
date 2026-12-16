#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "../../novaos2/native/novaos_boot_assets.h"

#define ID_COMBO_VER   100
#define ID_RAD_VBOX    101
#define ID_RAD_USB     102
#define ID_RAD_THISPC  103
#define ID_BTN_INSTALL 104
#define ID_BTN_CLOSE   105

static int g_stage = 0; /* 0 = 30s Preparing splash, 1 = Windows-style Setup screen */
static DWORD g_start_ms = 0;
static DWORD g_last_sec = 999;
static int g_spin_frame = 0;
static int g_mode = 0; /* 0=VBox, 1=USB, 2=ThisPC */
static HFONT g_ui_font = NULL;

static HWND g_lbl_ver = NULL, g_combo_ver = NULL;
static HWND g_rad_vbox = NULL, g_rad_usb = NULL, g_rad_pc = NULL;
static HWND g_btn_install = NULL, g_btn_close = NULL;

static uint32_t g_logo_bgra[BOOT_LOGO_W * BOOT_LOGO_H];
static uint32_t g_spin_bgra[BOOT_SPIN_W * BOOT_SPIN_H];

typedef struct {
    const char *label;
    const char *iso_name;
    const char *vm_name;
    const char *dl_url;
} VerSpec;

#define REL_28000 "https://github.com/aidaninvents/Nova-OS/releases/download/NovaOS_2.00_28000_Release"
#define REL_27900 "https://github.com/aidaninvents/Nova-OS/releases/download/NovaOS_2.00_FinalBeta_27900_Release"

static const VerSpec VERS[] = {
    { "Nova OS 2.00 RTM (Build 28000 x64)",         "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-2.00-x64",      REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 RTM (Build 28000 x86 32-bit)",  "NovaOS-2.00-28000-x86-32bit-EN.iso",      "NovaOS-2.00-x86",      REL_28000 "/NovaOS-2.00-28000-x86-32bit-EN.iso" },
    { "Nova OS 2.00.1 (Build 28000.1 x64)",         "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-2.00.1-x64",    REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00.2 (Build 28000.2 x64)",         "NovaOS-2.00.2-28000.2-x64-EN.iso",        "NovaOS-2.00.2-x64",    REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Final Beta (27900 x64)",        "NovaOS-2.00-FinalBeta-27900-x64-EN.iso",  "NovaOS-27900-x64",     REL_27900 "/NovaOS-2.00-FinalBeta-27900-x64-EN.iso" },
    { "Nova OS 2.00 Final Beta (27900 x86 32-bit)", "NovaOS-2.00-FinalBeta-27900-x86-32bit-EN.iso", "NovaOS-27900-x86", REL_27900 "/NovaOS-2.00-FinalBeta-27900-x86-32bit-EN.iso" },
    { "Nova OS 2.00 Beta 9 (Build 27800 x64)",      "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27800-x64",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 8 (Build 27700 x64)",      "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27700-x64",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 7 (Build 27600 x64)",      "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27600-x64",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 6 (Build 27500 x64)",      "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27500-x64",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 5 (Build 27400)",          "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27400",         REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 4 (Build 27300)",          "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27300",         REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 3 (Build 27200)",          "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27200",         REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 2 (Build 27100)",          "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27100",         REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 2.00 Beta 1 (Build 27000)",          "NovaOS-2.00-28000-x64-EN.iso",            "NovaOS-27000",         REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.03.5000.2 LTS (x64)",              "NovaOS-1.03.5000.2-x64-EN.iso",           "NovaOS-1.03.5000.2",   REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.03.5000.1 LTS (Frozen)",           "NovaOS-1.03.5000.2-x64-EN.iso",           "NovaOS-1.03.5000.1",   REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.03.5000 LTS",                      "NovaOS-1.03.5000.2-x64-EN.iso",           "NovaOS-1.03.5000",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.03.0000 - 1.03.4000",              "NovaOS-1.03.5000.2-x64-EN.iso",           "NovaOS-1.03",          REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.02.5000.1 LTS (EEOL Keep-Alive)",  "NovaOS-1.02.3000.1.iso",                  "NovaOS-1.02.5000.1",   REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.02.5000 LTS",                      "NovaOS-1.02.3000.1.iso",                  "NovaOS-1.02.5000",     REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.02.3000.1 (OG EEOL Keep-Alive)",   "NovaOS-1.02.3000.1.iso",                  "NovaOS-1.02.3000.1",   REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.02.0000.2 / 1.01.0000.2 / 1.00.0000.2 (Prep)", "NovaOS-1.02.3000.1.iso",      "NovaOS-1x-Prep",       REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
    { "Nova OS 1.00.0000.1 / 1.01.0000.1 / 1.02.0000.1 (.1)",   "NovaOS-1.02.3000.1.iso",      "NovaOS-1x-Dot1",       REL_28000 "/NovaOS-2.00-28000-x64-EN.iso" },
};
#define NUM_VERS ((int)(sizeof(VERS) / sizeof(VERS[0])))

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

/* Smooth anti-aliased alpha blend of g_logo_rle against bg_rgb (eliminates dark halo) */
static void draw_real_logo(HDC dst, int x0, int y0, int dw, int dh, uint32_t bg_rgb) {
    decode_logo_once();
    uint32_t tmp[BOOT_LOGO_W * BOOT_LOGO_H];
    uint8_t br = (uint8_t)(bg_rgb & 0xFF), bg_ = (uint8_t)((bg_rgb >> 8) & 0xFF), bb = (uint8_t)((bg_rgb >> 16) & 0xFF);
    for (int i = 0; i < BOOT_LOGO_W * BOOT_LOGO_H; i++) {
        uint32_t c = g_logo_bgra[i];
        uint8_t r = (uint8_t)((c >> 16) & 0xFF), g = (uint8_t)((c >> 8) & 0xFF), b = (uint8_t)(c & 0xFF);
        int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
        if (mx < 8) {
            tmp[i] = ((uint32_t)br << 16) | ((uint32_t)bg_ << 8) | (uint32_t)bb;
        } else {
            int a = mx * 2;
            if (a > 255) a = 255;
            uint8_t nr = (uint8_t)((r * a + br * (255 - a)) / 255);
            uint8_t ng = (uint8_t)((g * a + bg_ * (255 - a)) / 255);
            uint8_t nb = (uint8_t)((b * a + bb * (255 - a)) / 255);
            tmp[i] = ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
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

static int run_hidden(const char *cmd) {
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    char buf[1024];
    snprintf(buf, sizeof(buf), "cmd.exe /c %s", cmd);
    if (!CreateProcessA(NULL, buf, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}

static void get_exe_dir(char *out, size_t sz) {
    GetModuleFileNameA(NULL, out, (DWORD)sz);
    char *sl = strrchr(out, '\\');
    if (sl) *sl = '\0';
}

static bool resolve_iso(HWND hwnd, int ver_idx, char *iso_out, size_t sz) {
    char dir[MAX_PATH] = {0};
    get_exe_dir(dir, sizeof(dir));
    snprintf(iso_out, sz, "%s\\%s", dir, VERS[ver_idx].iso_name);
    if (GetFileAttributesA(iso_out) != INVALID_FILE_ATTRIBUTES) return true;

    snprintf(iso_out, sz, "%s\\og_patched_isos\\%s", dir, VERS[ver_idx].iso_name);
    if (GetFileAttributesA(iso_out) != INVALID_FILE_ATTRIBUTES) return true;

    char msg[512];
    snprintf(msg, sizeof(msg), "%s was not found in:\n%s\n\nDownload it from GitHub Release now?",
             VERS[ver_idx].iso_name, dir);
    if (MessageBoxA(hwnd, msg, "Nova OS 2.00 Setup", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;

    snprintf(iso_out, sz, "%s\\%s", dir, VERS[ver_idx].iso_name);
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "curl.exe -L -o \"%s\" \"%s\"", iso_out, VERS[ver_idx].dl_url);
    if (run_hidden(cmd) != 0 || GetFileAttributesA(iso_out) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(hwnd, "Download failed. Check your internet connection.", "Nova OS 2.00 Setup", MB_OK | MB_ICONERROR);
        return false;
    }
    return true;
}

static void do_run_vbox(HWND hwnd, int ver_idx) {
    const char *vbm = "C:\\Program Files\\Oracle\\VirtualBox\\VBoxManage.exe";
    if (GetFileAttributesA(vbm) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(hwnd, "VirtualBox was not found at C:\\Program Files\\Oracle\\VirtualBox.", "Nova OS 2.00 Setup", MB_OK | MB_ICONWARNING);
        return;
    }
    char iso[MAX_PATH];
    if (!resolve_iso(hwnd, ver_idx, iso, sizeof(iso))) return;

    char dir[MAX_PATH], vdi[MAX_PATH], cmd[2048];
    get_exe_dir(dir, sizeof(dir));
    snprintf(vdi, sizeof(vdi), "%s\\%s.vdi", dir, VERS[ver_idx].vm_name);

    snprintf(cmd, sizeof(cmd), "\"%s\" showvminfo \"%s\" >nul 2>&1", vbm, VERS[ver_idx].vm_name);
    if (run_hidden(cmd) != 0) {
        snprintf(cmd, sizeof(cmd), "\"%s\" createvm --name \"%s\" --ostype Other_64 --register", vbm, VERS[ver_idx].vm_name);
        run_hidden(cmd);
        snprintf(cmd, sizeof(cmd), "\"%s\" modifyvm \"%s\" --memory 2048 --cpus 2 --vram 64 --nic1 nat --audio-driver dsound --audio-controller ac97 --boot1 dvd --boot2 disk", vbm, VERS[ver_idx].vm_name);
        run_hidden(cmd);
        snprintf(cmd, sizeof(cmd), "\"%s\" storagectl \"%s\" --name \"IDE\" --add ide", vbm, VERS[ver_idx].vm_name);
        run_hidden(cmd);
        if (GetFileAttributesA(vdi) == INVALID_FILE_ATTRIBUTES) {
            snprintf(cmd, sizeof(cmd), "\"%s\" createhd --filename \"%s\" --size 2048", vbm, vdi);
            run_hidden(cmd);
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" storageattach \"%s\" --storagectl \"IDE\" --port 0 --device 0 --type hdd --medium \"%s\"", vbm, VERS[ver_idx].vm_name, vdi);
        run_hidden(cmd);
    } else {
        snprintf(cmd, sizeof(cmd), "\"%s\" controlvm \"%s\" poweroff >nul 2>&1", vbm, VERS[ver_idx].vm_name);
        run_hidden(cmd);
    }

    snprintf(cmd, sizeof(cmd), "\"%s\" storageattach \"%s\" --storagectl \"IDE\" --port 1 --device 0 --type dvddrive --medium \"%s\"", vbm, VERS[ver_idx].vm_name, iso);
    run_hidden(cmd);
    snprintf(cmd, sizeof(cmd), "\"%s\" modifyvm \"%s\" --boot1 dvd --boot2 disk", vbm, VERS[ver_idx].vm_name);
    run_hidden(cmd);
    snprintf(cmd, sizeof(cmd), "\"%s\" startvm \"%s\" --type gui", vbm, VERS[ver_idx].vm_name);
    run_hidden(cmd);
}

static void do_install_usb(HWND hwnd, int ver_idx) {
    char iso[MAX_PATH];
    if (!resolve_iso(hwnd, ver_idx, iso, sizeof(iso))) return;

    char usb_root[8] = {0};
    DWORD mask = GetLogicalDrives();
    for (int i = 2; i < 26; i++) {
        if (mask & (1U << i)) {
            char drv[4] = { (char)('A' + i), ':', '\\', '\0' };
            if (GetDriveTypeA(drv) == DRIVE_REMOVABLE) {
                snprintf(usb_root, sizeof(usb_root), "%c:", 'A' + i);
                break;
            }
        }
    }
    if (!usb_root[0]) {
        MessageBoxA(hwnd, "No removable USB drive detected. Plug in a USB drive and try again.", "Nova OS USB Setup", MB_OK | MB_ICONWARNING);
        return;
    }
    char msg[512];
    snprintf(msg, sizeof(msg), "Install %s to USB drive %s?\n\nThis will copy %s to %s\\NovaOS.iso.",
             VERS[ver_idx].label, usb_root, VERS[ver_idx].iso_name, usb_root);
    if (MessageBoxA(hwnd, msg, "Nova OS USB Setup", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    char dst[MAX_PATH];
    snprintf(dst, sizeof(dst), "%s\\NovaOS.iso", usb_root);
    if (CopyFileA(iso, dst, FALSE)) {
        MessageBoxA(hwnd, "Copied NovaOS.iso to USB drive successfully!", "Nova OS USB Setup", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxA(hwnd, "Failed to copy ISO to USB drive.", "Nova OS USB Setup", MB_OK | MB_ICONERROR);
    }
}

static void do_install_this_pc(HWND hwnd, int ver_idx) {
    char iso[MAX_PATH];
    if (!resolve_iso(hwnd, ver_idx, iso, sizeof(iso))) return;

    const char *warn =
        "Install Nova OS to This PC:\n\n"
        "This will shrink C:\\ by 2048 MB (2 GB), create a new FAT32 partition labeled NOVAOS (N:),\n"
        "and install the selected Nova OS ISO onto that new ~2 GB partition.\n\n"
        "Administrator privileges are required. Continue?";
    if (MessageBoxA(hwnd, warn, "Install Nova OS to This PC", MB_YESNO | MB_ICONWARNING) != IDYES) return;

    char dp_path[MAX_PATH], dir[MAX_PATH];
    get_exe_dir(dir, sizeof(dir));
    snprintf(dp_path, sizeof(dp_path), "%s\\novaos_part2gb.txt", dir);
    FILE *f = fopen(dp_path, "w");
    if (!f) { MessageBoxA(hwnd, "Cannot write diskpart script.", "Error", MB_OK | MB_ICONERROR); return; }
    fprintf(f, "select volume C\nshrink desired=2048 minimum=2048\ncreate partition primary\nformat fs=fat32 quick label=\"NOVAOS\"\nassign letter=N\n");
    fclose(f);

    char args[512];
    snprintf(args, sizeof(args), "/c diskpart /s \"%s\" && mkdir N:\\NovaOS && copy /Y \"%s\" N:\\NovaOS\\NovaOS.iso", dp_path, iso);
    SHELLEXECUTEINFOA sei = {0};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = "runas";
    sei.lpFile = "cmd.exe";
    sei.lpParameters = args;
    sei.nShow = SW_SHOW;
    if (ShellExecuteExA(&sei) && sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        CloseHandle(sei.hProcess);
        MessageBoxA(hwnd, "Created ~2 GB partition (N:\\NovaOS) and installed Nova OS image!", "Nova OS Setup", MB_OK | MB_ICONINFORMATION);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_start_ms = GetTickCount();
        g_ui_font = CreateFontA(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        SetTimer(hwnd, 1, 20, NULL); /* smooth 50 FPS bootspin */

        g_lbl_ver = CreateWindowA("STATIC", "Select Nova OS version:", WS_CHILD, 48, 146, 200, 22, hwnd, NULL, NULL, NULL);
        g_combo_ver = CreateWindowA("COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL, 48, 170, 540, 220, hwnd, (HMENU)ID_COMBO_VER, NULL, NULL);
        for (int i = 0; i < NUM_VERS; i++) SendMessageA(g_combo_ver, CB_ADDSTRING, 0, (LPARAM)VERS[i].label);
        SendMessageA(g_combo_ver, CB_SETCURSEL, 0, 0);

        g_rad_vbox = CreateWindowA("BUTTON", "Run in VirtualBox (Auto-create 2 GB VM & launch)", WS_CHILD | BS_AUTORADIOBUTTON | WS_GROUP, 48, 212, 500, 24, hwnd, (HMENU)ID_RAD_VBOX, NULL, NULL);
        g_rad_usb  = CreateWindowA("BUTTON", "Install to USB Drive", WS_CHILD | BS_AUTORADIOBUTTON, 48, 240, 500, 24, hwnd, (HMENU)ID_RAD_USB, NULL, NULL);
        g_rad_pc   = CreateWindowA("BUTTON", "Install to This PC (Shrink & create ~2 GB partition)", WS_CHILD | BS_AUTORADIOBUTTON, 48, 268, 500, 24, hwnd, (HMENU)ID_RAD_THISPC, NULL, NULL);
        SendMessageA(g_rad_vbox, BM_SETCHECK, BST_CHECKED, 0);

        g_btn_install = CreateWindowA("BUTTON", "Install Now", WS_CHILD | BS_DEFPUSHBUTTON, 360, 326, 130, 34, hwnd, (HMENU)ID_BTN_INSTALL, NULL, NULL);
        g_btn_close   = CreateWindowA("BUTTON", "Cancel", WS_CHILD | BS_PUSHBUTTON, 500, 326, 90, 34, hwnd, (HMENU)ID_BTN_CLOSE, NULL, NULL);

        HWND ctrls[8] = { g_lbl_ver, g_combo_ver, g_rad_vbox, g_rad_usb, g_rad_pc, g_btn_install, g_btn_close, NULL };
        for (int i = 0; ctrls[i]; i++) SendMessageA(ctrls[i], WM_SETFONT, (WPARAM)g_ui_font, TRUE);
        return 0;

    case WM_TIMER: {
        g_spin_frame = (g_spin_frame + 1) % BOOT_NEW_COUNT;
        DWORD el = (GetTickCount() - g_start_ms) / 1000U;
        if (g_stage == 0 && el >= 30U) {
            g_stage = 1;
            HWND ctrls[8] = { g_lbl_ver, g_combo_ver, g_rad_vbox, g_rad_usb, g_rad_pc, g_btn_install, g_btn_close, NULL };
            for (int i = 0; ctrls[i]; i++) ShowWindow(ctrls[i], SW_SHOW);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        RECT rc; GetClientRect(hwnd, &rc);
        if (g_stage == 0) {
            if (el != g_last_sec) { g_last_sec = el; InvalidateRect(hwnd, NULL, FALSE); }
            else {
                RECT sr = { (rc.right - 76) / 2, 178, (rc.right + 76) / 2, 254 };
                InvalidateRect(hwnd, &sr, FALSE);
            }
        } else {
            /* Only invalidate the spinner box so child controls never flicker! */
            RECT sr = { rc.right - 114, 34, rc.right - 38, 110 };
            InvalidateRect(hwnd, &sr, FALSE);
        }
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == ID_RAD_VBOX) g_mode = 0;
        else if (LOWORD(wp) == ID_RAD_USB) g_mode = 1;
        else if (LOWORD(wp) == ID_RAD_THISPC) g_mode = 2;
        else if (LOWORD(wp) == ID_BTN_INSTALL) {
            int sel = (int)SendMessageA(g_combo_ver, CB_GETCURSEL, 0, 0);
            if (sel < 0 || sel >= NUM_VERS) sel = 0;
            if (g_mode == 0) do_run_vbox(hwnd, sel);
            else if (g_mode == 1) do_install_usb(hwnd, sel);
            else do_install_this_pc(hwnd, sel);
        } else if (LOWORD(wp) == ID_BTN_CLOSE) {
            PostQuitMessage(0);
        }
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wp;
        SetBkMode(hdcStatic, TRANSPARENT);
        SetTextColor(hdcStatic, RGB(15, 23, 42));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }

    case WM_ERASEBKGND:
        return 1;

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
            RECT card = { 28, 20, rc.right - 28, rc.bottom - 66 };
            HBRUSH cbr = CreateSolidBrush(RGB(255, 255, 255));
            FillRect(mem, &card, cbr);
            DeleteObject(cbr);

            RECT hdr = { 28, 20, rc.right - 28, 124 };
            HBRUSH hbr = CreateSolidBrush(hdr_blue);
            FillRect(mem, &hdr, hbr);
            DeleteObject(hbr);

            draw_real_logo(mem, 44, 30, 84, 84, hdr_blue);

            HFONT fLogo = CreateFontA(34, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT fVer  = CreateFontA(34, 0, 0, 0, FW_LIGHT, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
            HFONT oldf = (HFONT)SelectObject(mem, fLogo);

            SetTextColor(mem, RGB(255, 255, 255));
            TextOutA(mem, 140, 52, "Nova OS", 7);

            SelectObject(mem, fVer);
            SetTextColor(mem, RGB(56, 189, 248));
            TextOutA(mem, 280, 52, "2.00", 4);

            draw_real_bootspin(mem, rc.right - 114, 34, 76, 76, g_spin_frame, hdr_blue);

            SelectObject(mem, oldf);
            DeleteObject(fLogo);
            DeleteObject(fVer);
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
        if (g_ui_font) DeleteObject(g_ui_font);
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
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(1));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "NovaSetup200";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, "NovaSetup200", "Nova OS 2.00 Setup",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 412, NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
