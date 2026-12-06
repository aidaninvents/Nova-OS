/*
 * novaos_i18n.h - Full system localization table for Nova OS 2.00 Beta 5.
 * Supports: en-US, it-IT, es-ES, fr-FR, de-DE, ja-JP.
 */
#ifndef NOVAOS_I18N_H
#define NOVAOS_I18N_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *code;   /* e.g. "us", "it", "es", "fr", "de", "gb", "pt", "jp" */
    const char *label;  /* Display name */
} NovaKbLayout;

const NovaKbLayout *novaos_kb_layouts(int *count_out);
const char *novaos_default_kb_for_lang(const char *lang);

/* Translate UI key for a given BCP-47 language tag ("it-IT", "es-ES", etc.) */
const char *novaos_i18n_tr(const char *lang, const char *key);

/* Translate an app ID display label ("files", "settings", "terminal", etc.) */
const char *novaos_i18n_app_label(const char *lang, const char *app_id, const char *fallback);

#ifdef __cplusplus
}
#endif
#endif /* NOVAOS_I18N_H */
