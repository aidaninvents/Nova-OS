#ifndef NOVAOS_JSON_H
#define NOVAOS_JSON_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    NJ_NULL = 0,
    NJ_BOOL,
    NJ_NUMBER,
    NJ_STRING,
    NJ_ARRAY,
    NJ_OBJECT
} NovaJsonType;

typedef struct NovaJson NovaJson;

struct NovaJson {
    NovaJsonType type;
    char *key;
    bool bval;
    double nval;
    char *sval;
    NovaJson **items;
    size_t count;
    size_t cap;
};

NovaJson *nj_parse(const char *text);
NovaJson *nj_parse_file(const char *path);
void nj_free(NovaJson *node);
char *nj_dump(const NovaJson *node);
bool nj_write_file(const char *path, const NovaJson *node);

NovaJson *nj_new_null(void);
NovaJson *nj_new_bool(bool v);
NovaJson *nj_new_number(double v);
NovaJson *nj_new_string(const char *s);
NovaJson *nj_new_array(void);
NovaJson *nj_new_object(void);

void nj_array_add(NovaJson *arr, NovaJson *val);
void nj_obj_set(NovaJson *obj, const char *key, NovaJson *val);
NovaJson *nj_obj_get(const NovaJson *obj, const char *key);
const char *nj_obj_str(const NovaJson *obj, const char *key, const char *def);
bool nj_obj_bool(const NovaJson *obj, const char *key, bool def);
double nj_obj_num(const NovaJson *obj, const char *key, double def);

#endif /* NOVAOS_JSON_H */
