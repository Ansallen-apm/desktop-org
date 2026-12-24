#include "autostart.h"
#include "win.h"

static const wchar_t kRun[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

static std::wstring Command() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, &path[0], DWORD(path.size())));
    return L"\"" + path + L"\"";
}

// Off when the entry points at another copy, so switching it on repairs a moved program.
bool IsAutostartOn(const wchar_t* name) {
    std::wstring v(32768, L'\0');
    DWORD bytes = DWORD(v.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, kRun, name, RRF_RT_REG_SZ, nullptr, &v[0], &bytes) != ERROR_SUCCESS) return false;
    return lstrcmpiW(v.c_str(), Command().c_str()) == 0;
}

bool SetAutostart(bool on, const wchar_t* name) {
    if (!on) {
        LSTATUS r = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, name);
        return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }
    std::wstring cmd = Command();
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRun, name, REG_SZ, cmd.c_str(),
                           DWORD((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}
