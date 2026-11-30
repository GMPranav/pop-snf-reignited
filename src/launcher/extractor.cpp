#include "extractor.h"
#include "common/sha256.h"
#include "engine/engine_version.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "miniz.h"

namespace fs = std::filesystem;

static const char *const APK_ENGINE_ENTRY = "lib/armeabi-v7a/libS3DClient.so";
static const char *const APK_ARCHIVE_ENTRY = "assets/S3DMain.smf";

bool is_game_installed(const char *target_dir) {
    std::error_code ec;
    fs::path root(target_dir);
    return fs::exists(root / "libS3DClient.so", ec) && fs::exists(root / "S3DMain.stk", ec);
}

// The Android startup splash: res/drawable/app_splash.png, or the same file in a qualified drawable folder
// (drawable-nodpi, drawable-hdpi, ...). Returns -1 if the APK has none.
static int find_splash(mz_zip_archive &zip) {
    int index = mz_zip_reader_locate_file(&zip, "res/drawable/app_splash.png", NULL, 0);
    if (index >= 0) return index;
    const mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count; ++i) {
        char name[512];
        mz_zip_reader_get_filename(&zip, i, name, sizeof(name));
        const std::string entry(name);
        if (entry.rfind("res/drawable", 0) == 0 && entry.size() >= 15 &&
            entry.compare(entry.size() - 15, 15, "/app_splash.png") == 0) {
            return (int)i;
        }
    }
    return -1;
}

static bool engine_is_supported(mz_zip_archive &zip, int index) {
    size_t size = 0;
    void *data = mz_zip_reader_extract_to_heap(&zip, (mz_uint)index, &size, 0);
    if (!data) return false;
    char hash[SHA256_HEX_LEN] = "";
    const bool ok = sha256_hex(data, size, hash) && strcmp(hash, ENGINE_SO_SHA256) == 0;
    mz_free(data);
    return ok;
}

bool extract_apk_to_dir(const char *apk_path, const char *target_dir, ExtractionProgressCallback callback,
                        bool allow_unknown_engine) {
    auto report = [&](float p, const char *msg) {
        if (callback) callback(p, msg);
    };

    fs::path out_root(target_dir);
    std::error_code ec;
    fs::create_directories(out_root, ec);

    report(0.10f, "Opening APK archive...");

    // Open APK archive using miniz zip reader
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_file(&zip, apk_path, 0)) {
        report(0.0f, "Error: Could not open APK file as a ZIP archive.");
        return false;
    }
    auto fail = [&](const char *msg) {
        mz_zip_reader_end(&zip);
        report(0.0f, msg);
        return false;
    };

    // Pre-flight check: verify the required files before writing anything to disk
    report(0.25f, "Locating required game files...");
    const int engine_index = mz_zip_reader_locate_file(&zip, APK_ENGINE_ENTRY, NULL, 0);
    if (engine_index < 0) return fail("Error: lib/armeabi-v7a/libS3DClient.so not found in APK.");
    const int archive_index = mz_zip_reader_locate_file(&zip, APK_ARCHIVE_ENTRY, NULL, 0);
    if (archive_index < 0) return fail("Error: assets/S3DMain.smf not found in APK.");

    report(0.30f, "Checking the game version...");
    if (!allow_unknown_engine && !engine_is_supported(zip, engine_index)) {
        return fail("Error: This APK is a different game version than the port supports (see SETUP.md).");
    }

    auto extract = [&](int index, const char *name) {
        const fs::path destination = out_root / name;
        return mz_zip_reader_extract_to_file(&zip, (mz_uint)index, destination.string().c_str(), 0) != 0;
    };

    // ARMv7 guest engine shared library
    report(0.40f, "Extracting libS3DClient.so...");
    if (!extract(engine_index, "libS3DClient.so")) return fail("Error: Failed to extract libS3DClient.so.");

    // Primary ShiVa3D asset package (renamed to S3DMain.stk)
    report(0.70f, "Extracting S3DMain.stk archive...");
    if (!extract(archive_index, "S3DMain.stk")) return fail("Error: Failed to extract S3DMain.smf.");

    // Splash graphic presented while the guest engine initializes (not an STK asset, and not required)
    report(0.90f, "Extracting Ubisoft startup splash...");
    const int splash_index = find_splash(zip);
    if (splash_index < 0 || !extract(splash_index, "app_splash.png")) {
        report(0.90f, "Startup splash not found in APK; continuing without it.");
    }

    mz_zip_reader_end(&zip);

    report(1.0f, "Extraction complete! Game is ready to play.");
    return true;
}
