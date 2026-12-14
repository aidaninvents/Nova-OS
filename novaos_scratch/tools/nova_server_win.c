#define _WIN32_WINNT 0x0601
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static char g_iso_path[MAX_PATH] = {0};
static char g_vol_id[48] = {0};
static uint64_t g_iso_size = 0;

static int verify_novaos_iso(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    _fseeki64(f, 0, SEEK_END);
    g_iso_size = (uint64_t)_ftelli64(f);
    if (g_iso_size < 0x9000) { fclose(f); return 0; }
    uint8_t pvd[2048];
    _fseeki64(f, 16 * 2048, SEEK_SET);
    size_t rd = fread(pvd, 1, sizeof(pvd), f);
    fclose(f);
    if (rd < 128 || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) return 0;
    memcpy(g_vol_id, pvd + 40, 32);
    g_vol_id[32] = '\0';
    for (int i = 31; i >= 0 && g_vol_id[i] == ' '; i--) g_vol_id[i] = '\0';
    for (int i = 0; g_vol_id[i]; i++) {
        if (g_vol_id[i] >= 'a' && g_vol_id[i] <= 'z') g_vol_id[i] -= 32;
    }
    return (strstr(g_vol_id, "NOVA") != NULL);
}

static void send_str(SOCKET s, const char *ctype, const char *body) {
    char hdr[512];
    int blen = (int)strlen(body);
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n",
        ctype, blen);
    send(s, hdr, hlen, 0);
    send(s, body, blen, 0);
}

static void send_iso(SOCKET s) {
    FILE *f = fopen(g_iso_path, "rb");
    if (!f) { send_str(s, "text/plain", "ISO missing"); return; }
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %llu\r\nConnection: close\r\n\r\n",
        (unsigned long long)g_iso_size);
    send(s, hdr, hlen, 0);
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        send(s, buf, (int)n, 0);
    }
    fclose(f);
}

int main(int argc, char **argv) {
    printf("==================================================\n");
    printf("  Nova OS Self-Hosted Update & Keep-Alive Server  \n");
    printf("==================================================\n\n");

    int port = 8099;
    if (argc >= 2) snprintf(g_iso_path, sizeof(g_iso_path), "%s", argv[1]);
    if (argc >= 3) port = atoi(argv[2]);

    if (!g_iso_path[0]) {
        printf("Enter path to your Nova OS .iso file: ");
        fflush(stdout);
        if (!fgets(g_iso_path, sizeof(g_iso_path), stdin)) return 1;
        size_t l = strlen(g_iso_path);
        while (l > 0 && (g_iso_path[l - 1] == '\n' || g_iso_path[l - 1] == '\r' || g_iso_path[l - 1] == '"')) {
            g_iso_path[--l] = '\0';
        }
        if (g_iso_path[0] == '"') memmove(g_iso_path, g_iso_path + 1, l);
    }

    if (!verify_novaos_iso(g_iso_path)) {
        printf("[ERROR] '%s' is not a valid Nova OS ISO (Volume ID must be NOVAOS_*).\n", g_iso_path);
        printf("Press Enter to exit..."); getchar();
        return 1;
    }

    printf("[OK] Verified Nova OS ISO: %s (Volume: %s, %llu MB)\n",
           g_iso_path, g_vol_id, (unsigned long long)(g_iso_size / (1024ULL * 1024ULL)));

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    SOCKET srv = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(srv, 16) != 0) {
        printf("[ERROR] Failed to bind port %d.\n", port);
        return 1;
    }

    printf("[LIVE] NovaServer listening on http://0.0.0.0:%d\n", port);
    printf("       In VirtualBox/QEMU Nova OS, connect to: http://10.0.2.2:%d\n", port);
    printf("       On real hardware (LAN), connect to:     http://<THIS_PC_IP>:%d\n\n", port);

    for (;;) {
        SOCKET cli = accept(srv, NULL, NULL);
        if (cli == INVALID_SOCKET) continue;
        char req[2048] = {0};
        int rn = recv(cli, req, sizeof(req) - 1, 0);
        if (rn > 0) {
            if (strstr(req, "GET /novaos.iso")) {
                printf("[REQ] Streaming /novaos.iso...\n");
                send_iso(cli);
            } else if (strstr(req, "GET /updates.json")) {
                char json[1024];
                snprintf(json, sizeof(json),
                    "{\"latest\":\"28000\",\"max_installable_build\":\"28000.1\",\"channel\":\"SelfHosted\","
                    "\"supported_versions\":[\"1.00.0000\",\"1.00.0000.1\",\"1.00.0000.2\","
                    "\"1.01.0000\",\"1.01.0000.1\",\"1.01.0000.2\","
                    "\"1.02.0000\",\"1.02.0000.1\",\"1.02.0000.2\","
                    "\"1.02.1000\",\"1.02.2000\",\"1.02.3000\",\"1.02.4000\",\"1.02.5000\","
                    "\"1.02.1000.1\",\"1.02.2000.1\",\"1.02.3000.1\",\"1.02.4000.1\",\"1.02.5000.1\"],"
                    "\"iso_url\":\"/novaos.iso\",\"volume\":\"%s\",\"eeol_bridge\":true}",
                    g_vol_id);
                send_str(cli, "application/json", json);
            } else if (strstr(req, "GET /notifications.json")) {
                send_str(cli, "application/json",
                    "{\"notices\":[{\"id\":\"selfhost-1\",\"title\":\"Self-Hosted NovaServer Connected\",\"body\":\"EEOL Keep-Alive Active (1.00.0000 - 1.02.5000.1)\"}]}");
            } else if (strstr(req, "GET /catalog.json")) {
                send_str(cli, "application/json", "{\"build\":\"28000\",\"packages\":[]}");
            } else {
                char html[1024];
                snprintf(html, sizeof(html),
                    "<html><body style='font-family:sans-serif;background:#0f172a;color:#e2e8f0;padding:32px'>"
                    "<h1>Nova OS Self-Hosted Server</h1>"
                    "<p>Loaded ISO: <b>%s</b> (%llu MB)</p>"
                    "<p>Endpoints: <a style='color:#38bdf8' href='/updates.json'>/updates.json</a> | "
                    "<a style='color:#38bdf8' href='/notifications.json'>/notifications.json</a> | "
                    "<a style='color:#38bdf8' href='/novaos.iso'>/novaos.iso</a></p>"
                    "</body></html>", g_vol_id, (unsigned long long)(g_iso_size / (1024ULL * 1024ULL)));
                send_str(cli, "text/html", html);
            }
        }
        closesocket(cli);
    }
    return 0;
}
