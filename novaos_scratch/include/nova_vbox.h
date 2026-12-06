#ifndef NOVA_VBOX_H
#define NOVA_VBOX_H

#include "nova_types.h"

typedef struct {
    char     name[128];
    bool     is_dir;
    uint64_t size;
} NovaSfEntry;

typedef struct {
    uint32_t root_handle;
    char     name[64];
} NovaSfShare;

bool vbox_sf_init(void);
bool vbox_sf_available(void);
int  vbox_sf_list_shares(NovaSfShare *out, int max_n);
int  vbox_sf_list_dir(uint32_t root, const char *subpath, NovaSfEntry *out, int max_n);
bool vbox_sf_read_file(uint32_t root, const char *path, uint8_t **data_out, size_t *sz_out);
bool vbox_sf_write_file(uint32_t root, const char *path, const void *data, size_t sz);
const char *vbox_sf_status_str(void);

#endif
