#ifndef EXTRACTOR_H
#define EXTRACTOR_H

#include <functional>

typedef std::function<void(float progress, const char *status_msg)> ExtractionProgressCallback;

// Check that the files the game cannot start without exist in the directory (the startup splash is optional)
bool is_game_installed(const char *target_dir = ".");

// Extract the engine library, STK archive and (if present) the Android startup splash from an APK. Paths are UTF-8.
// Nothing is written unless the APK holds the supported engine library (engine/engine_version.h), unless
// allow_unknown_engine is set.
bool extract_apk_to_dir(const char *apk_path, const char *target_dir = ".", ExtractionProgressCallback callback = nullptr,
                        bool allow_unknown_engine = false);

#endif // EXTRACTOR_H
