#include "languages.h"

#include <string.h>

const language_t g_supported_languages[] = {
    { "en", 0,  "English [en]" },
    { "es", 4,  "Spanish [es]" },
    { "fr", 1,  "French [fr]" },
    { "de", 2,  "German [de]" },
    { "it", 3,  "Italian [it]" },
    { "pt", 5,  "Portuguese [pt]" },
    { "ru", 6,  "Russian [ru]" },
    { "ja", 7,  "Japanese [ja]" },
    { "zh", 8,  "Chinese [zh]" },
    { "ko", 9,  "Korean [ko]" },
    { "ar", 10, "Arabic [ar]" },
    { "tr", 11, "Turkish [tr]" },
};
const int g_supported_language_count = (int)(sizeof(g_supported_languages) / sizeof(g_supported_languages[0]));

int language_index(const char *code) {
    if (!code) return -1;
    for (int i = 0; i < g_supported_language_count; ++i) {
        if (_stricmp(code, g_supported_languages[i].code) == 0) return i;
    }
    return -1;
}
