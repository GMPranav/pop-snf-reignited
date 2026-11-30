#ifndef COMMON_WIN32_DISPLAY_TWEAKS_H
#define COMMON_WIN32_DISPLAY_TWEAKS_H
/* Per-executable Windows display settings (current user registry), shared by the game and the launcher. */

#include <string>

/* Adds DISABLEDXMAXIMIZEDWINDOWEDMODE to the compatibility flags of exe_path, keeping flags already there.
 * Returns true if the flag is present afterwards. */
bool ensure_compatibility_flags(const std::string &exe_path, bool log = false);

/* Writes the Windows graphics preference of exe_path (0 = system default, 1 = power saving, 2 = high performance)
 * and turns the swap effect upgrade off. Other settings stored in the same value are kept. */
void apply_windows_gpu_preference(const std::string &exe_path, int preference);

/* The new registry string for a given old one (exposed for tests) */
std::string merge_gpu_preference_value(const std::string &current, int preference);

#endif /* COMMON_WIN32_DISPLAY_TWEAKS_H */
