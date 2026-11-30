#include "screenshots.h"
#include "video.h"
#include "bridge/bridge_gles.h"

#include <direct.h>
#include <io.h>
#include <stdio.h>
#include <string.h>

const char *screenshot_dir(void) {
    static char s_prefix[64] = "";
    if (!s_prefix[0]) {
        if (_access("screenshots", 0) == 0) {
            strcpy(s_prefix, "screenshots/");
        } else if (_access("../screenshots", 0) == 0) {
            strcpy(s_prefix, "../screenshots/");
        } else {
            _mkdir("screenshots");
            strcpy(s_prefix, "screenshots/");
        }
    }
    return s_prefix;
}

void screenshot_save(const char *name) {
    char path[256];
    snprintf(path, sizeof(path), "%s%s", screenshot_dir(), name);
    bridge_gles_save_screenshot(path, g_video.window_w, g_video.window_h);
}
