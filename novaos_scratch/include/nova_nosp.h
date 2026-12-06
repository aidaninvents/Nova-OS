#ifndef NOVA_NOSP_H
#define NOVA_NOSP_H

#include "nova_types.h"
#include "nova_boot.h"

/* Built-in & server-downloaded .NOSP binary format:
 * Compressed or raw package envelope:
 *   char magic[8] = "NOSP275\0"
 *   char id[32]
 *   char filename[48]
 *   char version[24]
 *   uint32_t elf_size
 *   uint32_t flags
 *   uint8_t elf_bytes[elf_size]
 */
#define NOSP275_MAGIC "NOSP275"

typedef struct __attribute__((packed)) {
    char     magic[8];
    char     id[32];
    char     filename[48];
    char     version[24];
    uint32_t elf_size;
    uint32_t flags;
} Nosp275Hdr;

/* Syscall / Kernel Service Table passed to standalone ELF64 .NOSP user apps! */
typedef struct {
    uint32_t api_version; /* 0x27500 */
    void *(*malloc_fn)(size_t);
    void  (*free_fn)(void *);
    void  (*log_fn)(const char *fmt, ...);
    uint64_t (*timer_ms_fn)(void);
    /* Window & Graphics */
    void *(*win_create_fn)(const char *app_id, const char *title, int w, int h,
                           void *ud, void *render_cb, void *ev_cb, void *close_cb);
    void  (*win_close_fn)(void *win);
    void  (*fill_rect_fn)(int x, int y, int w, int h, uint32_t argb);
    void  (*fill_rrect_fn)(int x, int y, int w, int h, int r, uint32_t argb);
    void  (*draw_text_fn)(int fid, int x, int y, uint32_t color, const char *utf8);
    int   (*measure_text_fn)(int fid, const char *utf8);
    void  (*draw_button_fn)(int x, int y, int w, int h, const char *lbl, int primary, int mx, int my);
    void  (*get_mouse_fn)(int *x, int *y, int *btn);
    bool  (*is_dark_fn)(void);
    /* Filesystem (FAT32 C:\) */
    bool  (*vfs_read_fn)(const char *path, uint8_t **data, size_t *sz);
    bool  (*vfs_write_fn)(const char *path, const void *data, size_t sz);
    int   (*vfs_list_fn)(const char *path, void *entries, int max_n);
    bool  (*vfs_mkdir_fn)(const char *path);
    bool  (*vfs_delete_fn)(const char *path);
    /* Network (e1000 + TCP/HTTP/HTTPS) */
    bool  (*http_get_fn)(const char *url, uint8_t **data, size_t *sz, int *st, char *err, size_t esz);
    bool  (*ping_fn)(const char *host, int *rtt_ms);
    void  (*disk_info_fn)(int idx, char *out, size_t sz);
    void  (*rtc_fn)(int *y, int *mo, int *d, int *h, int *mi, int *s);
    const char *(*arg_fn)(void);
    void  (*clip_push_fn)(int x, int y, int w, int h);
    void  (*clip_pop_fn)(void);
    void  (*draw_pixel_fn)(int x, int y, uint32_t argb);
    /* v0x27502 Multimedia + Chrome DOM Extensions */
    uint32_t *(*decode_jpg_fn)(const uint8_t *jpg, size_t len, int *w_out, int *h_out);
    uint32_t *(*scale_argb_fn)(const uint32_t *src, int sw, int sh, int dw, int dh);
    void  (*draw_argb_fn)(int x, int y, int w, int h, const uint32_t *argb);
    bool  (*audio_play_fn)(const int16_t *pcm, size_t frames, uint32_t rate, int ch);
    void  (*audio_tone_fn)(int freq_hz, int ms);
    int   (*app_ctl_fn)(const char *cmd, const char *arg, char *out, size_t osz);
} NovaAppApi;

const NovaAppApi *nosp_get_api(void);

/* Load & start a downloaded ELF64 binary at C:\Apps\<id>.elf */
bool nosp_launch_elf(const char *app_id, const char *arg);

/* Unpack a .NOSP package into custom directory (C:\Apps or C:\Drivers) */
bool nosp_unpack_to_path(const uint8_t *pkg, size_t pkg_len, const char *dir, const char *ext,
                         char *id_out, size_t isz, char *err, size_t esz);

/* Unpack a .NOSP package into C:\Apps\<id>.elf */
bool nosp_unpack_to_apps(const uint8_t *pkg, size_t pkg_len, char *id_out, size_t isz, char *err, size_t esz);

/* Real PE32 / PE32+ Windows .EXE Analyzer & Mini Win32 Runner */
typedef struct {
    bool     valid_pe;
    bool     is_64bit;
    uint16_t machine;
    uint32_t entry_rva;
    uint64_t image_base;
    uint32_t image_size;
    int      num_sections;
    char     dlls[24][48];
    int      dll_count;
    char     unsupported_apis[16][64];
    int      unsupported_count;
    bool     can_run_native_win32;
    char     summary[256];
} PeInspectInfo;

bool pe_inspect_buffer(const uint8_t *buf, size_t len, PeInspectInfo *out);
bool pe_execute_subset(const uint8_t *buf, size_t len, char *console_out, size_t csz,
                       char *msgbox_title, char *msgbox_body);

/* Built-in fallback hosts for Browser & EXEtoNOSP if opened directly */
void app_open_browser(const char *start_url);
void app_open_exetonosp(const char *arg_path);
void app_open_imageviewer(const char *bmp_path);
void app_open_notepad(const char *file_path);

#endif
