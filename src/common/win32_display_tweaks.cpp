#include "win32_display_tweaks.h"

#include <windows.h>
#include <cstdio>

namespace {

constexpr const char *kLayersKey = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
constexpr const char *kGpuKey = "Software\\Microsoft\\DirectX\\UserGpuPreferences";
constexpr const char *kCompatFlag = "DISABLEDXMAXIMIZEDWINDOWEDMODE";

/* Reads a REG_SZ value; empty if absent */
std::string read_value(HKEY key, const std::string &name) {
    char buf[1024] = {0};
    DWORD size = sizeof(buf) - 1;
    DWORD type = 0;
    if (RegQueryValueExA(key, name.c_str(), NULL, &type, (LPBYTE)buf, &size) != ERROR_SUCCESS || type != REG_SZ) {
        return std::string();
    }
    return std::string(buf);
}

bool write_value(HKEY key, const std::string &name, const std::string &value) {
    return RegSetValueExA(key, name.c_str(), 0, REG_SZ, (const BYTE *)value.c_str(), (DWORD)value.size() + 1) == ERROR_SUCCESS;
}

}  // namespace

bool ensure_compatibility_flags(const std::string &exe_path, bool log) {
    HKEY key;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, kLayersKey, 0, NULL, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, NULL, &key, NULL) !=
        ERROR_SUCCESS) {
        return false;
    }
    const std::string current = read_value(key, exe_path);
    bool present = current.find(kCompatFlag) != std::string::npos;
    if (!present) {
        /* A space separated token list; "~" is the prefix Windows uses for a fresh entry */
        const std::string value = (current.empty() ? std::string("~") : current) + " " + kCompatFlag;
        present = write_value(key, exe_path, value);
        if (present && log) printf("[+] Applied DWM windowed composition compatibility flag: \"%s\"\n", value.c_str());
    }
    RegCloseKey(key);
    return present;
}

std::string merge_gpu_preference_value(const std::string &current, int preference) {
    /* The value is a list of "Name=Value;" settings */
    std::string result;
    if (preference > 0) result += "GpuPreference=" + std::to_string(preference) + ";";
    result += "SwapEffectUpgradeEnable=0;";

    size_t start = 0;
    while (start < current.size()) {
        size_t end = current.find(';', start);
        if (end == std::string::npos) end = current.size();
        const std::string setting = current.substr(start, end - start);
        start = end + 1;
        if (setting.empty() || setting.rfind("GpuPreference=", 0) == 0 || setting.rfind("SwapEffectUpgradeEnable=", 0) == 0) {
            continue;
        }
        result += setting + ";";
    }
    return result;
}

void apply_windows_gpu_preference(const std::string &exe_path, int preference) {
    HKEY key;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, kGpuKey, 0, NULL, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, NULL, &key, NULL) !=
        ERROR_SUCCESS) {
        return;
    }
    const std::string current = read_value(key, exe_path);
    const std::string wanted = merge_gpu_preference_value(current, preference);
    if (wanted != current) write_value(key, exe_path, wanted);
    RegCloseKey(key);
}
