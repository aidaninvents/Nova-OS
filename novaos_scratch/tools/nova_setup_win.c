#include <windows.h>
#include <stdio.h>

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hInst; (void)hPrev; (void)lpCmd; (void)nShow;
    const char *msg =
        "Nova OS 2.00 Final Beta (Build 27900) - Windows Setup\n\n"
        "This bare-metal operating system boots directly on x86_64/x86 PCs\n"
        "(including 2024 HP 15-fd0xxx laptops) or inside VirtualBox / QEMU.\n\n"
        "Click YES to launch Nova OS in VirtualBox (if installed),\n"
        "or NO to open the ISO folder so you can flash it to a USB drive.";
    int r = MessageBoxA(NULL, msg, "Nova OS 2.00 (Build 27900) Setup", MB_YESNOCANCEL | MB_ICONINFORMATION);
    if (r == IDYES) {
        if (GetFileAttributesA("C:\\Program Files\\Oracle\\VirtualBox\\VirtualBox.exe") != INVALID_FILE_ATTRIBUTES) {
            ShellExecuteA(NULL, "open", "C:\\Program Files\\Oracle\\VirtualBox\\VirtualBox.exe", NULL, NULL, SW_SHOWNORMAL);
        } else {
            MessageBoxA(NULL, "VirtualBox was not found at C:\\Program Files\\Oracle\\VirtualBox.\nPlease flash the Nova OS .iso to a USB drive with Rufus or install VirtualBox.", "Nova OS Setup", MB_OK | MB_ICONWARNING);
        }
    } else if (r == IDNO) {
        char dir[MAX_PATH] = {0};
        GetModuleFileNameA(NULL, dir, sizeof(dir));
        char *sl = strrchr(dir, '\\');
        if (sl) *sl = '\0';
        ShellExecuteA(NULL, "open", dir, NULL, NULL, SW_SHOWNORMAL);
    }
    return 0;
}
