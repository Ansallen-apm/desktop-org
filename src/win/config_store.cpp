#include "config_store.h"
#include "config_format.h"
#include "screen.h"
#include <shlobj.h>

std::wstring ConfigStore::DefaultPath() {
    PWSTR p = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &p))) dir = p;
    CoTaskMemFree(p);
    if (dir.empty()) {  // no profile folder: next to the program rather than at the root of the current drive
        wchar_t exe[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        dir = exe;
        dir.erase(dir.find_last_of(L"\\/") == std::wstring::npos ? 0 : dir.find_last_of(L"\\/"));
    }
    return dir + L"\\DesktopOrg\\config.ini";
}

// busy = another program has the file open right now, so trying again shortly can help.
static bool ReadAll(const std::wstring& path, std::string& out, bool& busy) {
    busy = false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        busy = GetLastError() == ERROR_SHARING_VIOLATION || GetLastError() == ERROR_LOCK_VIOLATION;
        return false;
    }
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart <= 4 * 1024 * 1024;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = out.empty() || (ReadFile(f, &out[0], DWORD(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(f);
    return ok;
}

static std::wstring Decode(const std::string& s) {
    const bool bom = s.compare(0, 3, "\xEF\xBB\xBF") == 0;
    const char* p = s.data() + (bom ? 3 : 0);
    int n = static_cast<int>(s.size()) - (bom ? 3 : 0);
    // Files we write have the mark. One edited by hand may not: UTF-8 if it is valid as such, else the system code page.
    const bool utf8 = bom || (n > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, n, nullptr, 0) > 0);
    UINT cp = utf8 ? CP_UTF8 : CP_ACP;
    int len = n > 0 ? MultiByteToWideChar(cp, 0, p, n, nullptr, 0) : 0;
    std::wstring w(len, L'\0');
    if (len > 0) MultiByteToWideChar(cp, 0, p, n, &w[0], len);
    return w;
}

// Copies the file next to itself without replacing an earlier backup. Returns the copy's path, or nothing.
static std::wstring BackUp(const std::wstring& path, const wchar_t* suffix) {
    for (int n = 1; n <= 20; ++n) {
        std::wstring to = path + suffix + (n > 1 ? L"." + std::to_wstring(n) : L"");
        if (CopyFileW(path.c_str(), to.c_str(), TRUE)) return to;
        if (GetLastError() != ERROR_FILE_EXISTS) break;
    }
    return L"";
}

LoadedConfig ConfigStore::Load() const {
    LoadedConfig r;
    m_keepFile = false;
    DWORD attr = GetFileAttributesW(m_path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return r;
    }

    // Sync and antivirus tools hold files open for a moment.
    std::string raw;
    bool read = false;
    bool busy = false;
    for (int attempt = 0; attempt < 10 && !(read = ReadAll(m_path, raw, busy)) && busy; ++attempt) Sleep(100);
    if (!read) {
        m_keepFile = true;
        r.status = LoadedConfig::Unreadable;
        r.backup = m_path;
        return r;
    }
    ConfigStatus st = ParseConfig(Decode(raw), r.zones, &r.skipped);
    if (st == ConfigStatus::Ok) {
        r.status = LoadedConfig::Loaded;
        // The next save drops what could not be read, so keep a copy of the file as it is.
        if (r.skipped > 0) {
            r.backup = BackUp(m_path, L".corrupt.bak");
            if (r.backup.empty()) { m_keepFile = true; r.backup = m_path; }
            else Save(r.zones);  // so this is reported once, not at every start
        }
        return r;
    }
    if (st == ConfigStatus::Legacy) {
        r.status = LoadedConfig::Upgraded;
        r.rulesLost = LostAllRules(r.zones);
        Box v = VirtualScreen();
        ConvertLegacyCoordinates(r.zones, {v.left, v.top}, static_cast<int>(GetDpiForSystem()));
        // Without a backup the old file stays as it is and is converted again next time.
        r.backup = BackUp(m_path, L".v1.bak");
        if (!r.backup.empty()) Save(r.zones);
        else r.backup = m_path;
        return r;
    }
    r.zones.clear();
    r.backup = BackUp(m_path, L".corrupt.bak");
    r.status = LoadedConfig::Corrupt;
    if (r.backup.empty()) {  // never replace the only copy
        m_keepFile = true;
        r.status = LoadedConfig::Unreadable;
        r.backup = m_path;
    } else {
        DeleteFileW(m_path.c_str());  // the copy is kept; otherwise this would be reported at every start
    }
    return r;
}

bool ConfigStore::Save(const std::vector<Zone>& zones) const {
    if (m_keepFile) return false;
    size_t slash = m_path.find_last_of(L'\\');
    if (slash != std::wstring::npos) CreateDirectoryW(m_path.substr(0, slash).c_str(), nullptr);

    std::wstring text = SerializeConfig(zones);
    int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &bytes[0], len, nullptr, nullptr);
    bytes.insert(0, "\xEF\xBB\xBF");

    std::wstring tmp = m_path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = WriteFile(f, bytes.data(), DWORD(bytes.size()), &put, nullptr) && put == bytes.size() && FlushFileBuffers(f);
    CloseHandle(f);
    ok = ok && MoveFileExW(tmp.c_str(), m_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
