/* APK extraction with synthetic packages, in folders with non-ASCII names. */
#include "extractor.h"
#include "test_util.h"
#include "miniz.h"

#include <filesystem>
#include <initializer_list>
#include <string>

namespace fs = std::filesystem;

/* "测试 ünïcode" as UTF-8, whatever the source and execution character sets are */
static const char *const UNICODE_DIR = "\xE6\xB5\x8B\xE8\xAF\x95 \xC3\xBCn\xC3\xAF""code";

static fs::path utf8_path(const std::string &utf8) {
    return fs::path(reinterpret_cast<const char8_t *>(utf8.c_str()));
}

static bool make_apk(const std::string &path, std::initializer_list<const char *> entries) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_writer_init_file(&zip, path.c_str(), 0)) return false;
    bool ok = true;
    for (const char *entry : entries) ok = ok && mz_zip_writer_add_mem(&zip, entry, entry, strlen(entry), 6);
    ok = ok && mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return ok;
}

int main(void) {
    std::error_code ec;
    const fs::path root = fs::current_path() / "extractor_test";
    fs::remove_all(root, ec);
    const fs::path source = root / utf8_path(UNICODE_DIR);
    fs::create_directories(source, ec);
    CHECK(fs::is_directory(source, ec));

    const std::string apk = (source / utf8_path(std::string(UNICODE_DIR) + ".apk")).string();
    const char *so = "lib/armeabi-v7a/libS3DClient.so";
    const char *smf = "assets/S3DMain.smf";
    CHECK(make_apk(apk, { so, smf, "res/drawable-nodpi/app_splash.png" }));

    /* An unsupported engine library is refused before anything is written */
    std::string message;
    auto record = [&message](float, const char *m) { message = m; };
    const std::string refused = (root / "refused").string();
    CHECK(!extract_apk_to_dir(apk.c_str(), refused.c_str(), record));
    CHECK(message.find("different game version") != std::string::npos);
    CHECK(!fs::exists(fs::path(refused) / "libS3DClient.so", ec));
    CHECK(!fs::exists(fs::path(refused) / "S3DMain.stk", ec));

    /* Into a non-ASCII folder; the splash is found in a qualified drawable folder */
    const std::string target = (source / "game").string();
    CHECK(!is_game_installed(target.c_str()));
    CHECK(extract_apk_to_dir(apk.c_str(), target.c_str(), record, true));
    CHECK(fs::exists(fs::path(target) / "libS3DClient.so", ec));
    CHECK(fs::exists(fs::path(target) / "S3DMain.stk", ec));
    CHECK(fs::exists(fs::path(target) / "app_splash.png", ec));
    CHECK(fs::file_size(fs::path(target) / "S3DMain.stk", ec) == strlen(smf));
    CHECK(is_game_installed(target.c_str()));

    /* The splash is optional */
    const std::string bare = (root / "bare.apk").string();
    CHECK(make_apk(bare, { so, smf }));
    const std::string bare_target = (root / "bare").string();
    CHECK(extract_apk_to_dir(bare.c_str(), bare_target.c_str(), record, true));
    CHECK(!fs::exists(fs::path(bare_target) / "app_splash.png", ec));
    CHECK(is_game_installed(bare_target.c_str()));

    /* The engine library and archive are not */
    const std::string broken = (root / "broken.apk").string();
    CHECK(make_apk(broken, { so }));
    CHECK(!extract_apk_to_dir(broken.c_str(), (root / "broken").string().c_str(), record, true));
    CHECK(message.find("S3DMain.smf") != std::string::npos);
    CHECK(!extract_apk_to_dir((root / "none.apk").string().c_str(), (root / "none").string().c_str(), record, true));

    fs::remove_all(root, ec);
    return test_result();
}
