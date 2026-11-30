#include "launcher_system.h"
#include "extractor.h"
#include "config.h"
#include "common/win32_display_tweaks.h"

#include <windows.h>
#include <commdlg.h>
#include <sys/stat.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static const char *const GAME_EXE = "PoPSnF_Reignited.exe";
static std::string s_app_dir = ".";

void init_app_dir(void) {
    // Narrow Windows APIs are UTF-8 (see src/res/app.manifest), so this works in any folder
    char exe_path[MAX_PATH * 4];
    if (GetModuleFileNameA(NULL, exe_path, sizeof(exe_path))) {
        char *last_slash = strrchr(exe_path, '\\');
        if (!last_slash) last_slash = strrchr(exe_path, '/');
        if (last_slash) {
            *last_slash = '\0';
            s_app_dir = exe_path;
            SetCurrentDirectoryA(exe_path);
        }
    }
}

const std::string &app_dir(void) { return s_app_dir; }

/* ---- APK picker ---- */

static std::string to_utf8(const wchar_t *wide) {
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    if (size <= 1) return std::string();
    std::string out((size_t)size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, &out[0], size, NULL, NULL);
    out.resize((size_t)size - 1);
    return out;
}

std::string open_apk_dialog(void) {
    // The wide dialog handles any file name, including on Windows versions without the UTF-8 code page
    wchar_t filename[32768] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = NULL;
    ofn.lpstrFilter = L"Prince of Persia APK (*.apk)\0*.apk;*.zip\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filename;
    ofn.nMaxFile = (DWORD)(sizeof(filename) / sizeof(filename[0]));
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = L"Select Prince of Persia: Shadow and the Flame APK";
    const bool picked = GetOpenFileNameW(&ofn) != 0;
    SetCurrentDirectoryA(s_app_dir.c_str());
    return picked ? to_utf8(filename) : std::string();
}

/* ---- Extraction ---- */

static std::atomic<float> s_extract_progress(0.0f);
static std::string s_extract_status = "Ready";
static std::mutex s_extract_mutex;
static std::atomic<bool> s_extract_done(false);
static std::atomic<bool> s_extract_success(false);
static std::thread s_extract_thread;
static bool s_extracting = false;
static std::string s_extract_result;

void start_extraction(const std::string &apk_path) {
    wait_for_extraction();
    s_extract_progress = 0.01f;
    {
        std::lock_guard<std::mutex> lock(s_extract_mutex);
        s_extract_status = "Starting extraction...";
    }
    s_extract_done = false;
    s_extract_success = false;
    s_extracting = true;
    const std::string target = s_app_dir;
    s_extract_thread = std::thread([apk_path, target]() {
        bool ok = extract_apk_to_dir(apk_path.c_str(), target.c_str(), [](float p, const char *msg) {
            s_extract_progress = p;
            std::lock_guard<std::mutex> lock(s_extract_mutex);
            s_extract_status = msg;
        });
        s_extract_success = ok;
        s_extract_done = true;
    });
}

bool extraction_running(void) { return s_extracting; }
float extraction_progress(void) { return s_extract_progress.load(); }
const std::string &extraction_result(void) { return s_extract_result; }

std::string extraction_status(void) {
    std::lock_guard<std::mutex> lock(s_extract_mutex);
    return s_extract_status;
}

void wait_for_extraction(void) {
    if (s_extract_thread.joinable()) s_extract_thread.join();
}

void poll_extraction(void) {
    if (!s_extracting || !s_extract_done.load()) return;
    wait_for_extraction();
    s_extracting = false;
    if (s_extract_success.load()) {
        s_extract_result = "Game assets extracted. Ready to play.";
    } else {
        std::string reason = extraction_status();
        if (reason.rfind("Error: ", 0) == 0) reason.erase(0, 7);
        s_extract_result = "Extraction failed: " + reason;
    }
}

/* ---- Starting the game ---- */

static std::string game_exe_path(void) { return s_app_dir + "\\" + GAME_EXE; }

void apply_game_display_settings(int gpu_preference) {
    const std::string exe = game_exe_path();
    ensure_compatibility_flags(exe);
    apply_windows_gpu_preference(exe, gpu_preference);
}

void launch_game(bool debug) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);

    apply_game_display_settings(g_config.gpu_preference);

    std::string cmd = "\"" + game_exe_path() + "\"";
    if (debug) cmd += " --debug";
    std::vector<char> cmd_buf(cmd.begin(), cmd.end());
    cmd_buf.push_back('\0');

    if (CreateProcessA(NULL, cmd_buf.data(), NULL, NULL, FALSE, 0, NULL, s_app_dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        exit(0);
    }
    const std::string error = std::string("Failed to start ") + GAME_EXE + ". Make sure it exists in this directory.";
    MessageBoxA(NULL, error.c_str(), "Launch Error", MB_ICONERROR);
}

/* ---- Save data ---- */

static fs::path saves_dir(void) { return fs::path(s_app_dir) / "Saves"; }
static fs::path primary_save(void) { return saves_dir() / "POP2SaveData.sts"; }

std::string save_file_path(void) { return primary_save().string(); }

bool has_save_file(void) {
    std::error_code ec;
    if (!fs::is_directory(saves_dir(), ec)) return false;
    for (const auto &entry : fs::directory_iterator(saves_dir(), ec)) {
        if (entry.path().extension() == ".sts") return true;
    }
    return false;
}

std::string save_file_info(void) {
    std::error_code ec;
    const fs::path path = primary_save();
    if (!fs::exists(path, ec)) return "No save data found (fresh game state)";
    const auto size = fs::file_size(path, ec);
    struct stat st;
    char time_buf[64] = "";
    if (stat(path.string().c_str(), &st) == 0) {
        struct tm *tm_info = localtime(&st.st_mtime);
        if (tm_info) strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "File: %s\nSize: %.1f KB (%llu bytes)\nLast Modified: %s",
             path.filename().string().c_str(), (float)size / 1024.0f, (unsigned long long)size, time_buf);
    return buf;
}

bool delete_save_data(void) {
    std::error_code ec;
    if (!fs::is_directory(saves_dir(), ec)) return false;
    bool deleted_any = false;
    std::vector<fs::path> saves;
    for (const auto &entry : fs::directory_iterator(saves_dir(), ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".sts") saves.push_back(entry.path());
    }
    for (const fs::path &save : saves) {
        // Keep a safety backup before deleting the primary save
        if (save.filename() == "POP2SaveData.sts") {
            fs::path backup = save;
            backup += ".bak";
            fs::copy_file(save, backup, fs::copy_options::overwrite_existing, ec);
        }
        if (fs::remove(save, ec)) deleted_any = true;
    }
    return deleted_any;
}
