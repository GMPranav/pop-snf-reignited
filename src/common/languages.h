#ifndef COMMON_LANGUAGES_H
#define COMMON_LANGUAGES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *code;      /* config.ini "Language" value */
    uint32_t engine_id;    /* value GetDeviceLanguage reports to the engine */
    const char *label;     /* launcher list entry */
} language_t;

/* In the order the launcher lists them */
extern const language_t g_supported_languages[];
extern const int g_supported_language_count;

/* Index into g_supported_languages for a code (case-insensitive), or -1 */
int language_index(const char *code);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_LANGUAGES_H */
