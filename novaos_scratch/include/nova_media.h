#ifndef NOVA_MEDIA_H
#define NOVA_MEDIA_H

#include "nova_types.h"

typedef enum {
    MEDIA_DVD = 0,
    MEDIA_USB,
    MEDIA_FLOPPY
} NovaMediaKind;

typedef struct {
    NovaMediaKind kind;
    bool present;
    char label[48];
    char hw_info[64];
} NovaMediaDev;

typedef struct {
    char     name[96];
    char     path[160];
    bool     is_dir;
    uint32_t size;
} NovaMediaFile;

void media_init(void);
void media_scan_all(NovaMediaDev devs_out[3]);
int  media_list_dir(NovaMediaKind kind, const char *subpath, NovaMediaFile *out, int max_n);
bool media_read_file(NovaMediaKind kind, const char *path, uint8_t **data_out, size_t *sz_out);
uint32_t media_generation(void);
bool media_poll_changes(char *msg_out, size_t msz);

#endif
