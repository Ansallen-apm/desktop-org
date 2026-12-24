#include "config_store.h"
#include "config_format.h"
#include "screen.h"
#include <shlobj.h>

std::wstring ConfigStore::DefaultPath() {
    PWSTR p = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &p))) dir = p;
    CoTaskMemFree(p);
    return dir + L"\\DesktopOrg\\config.ini";
}

static bool ReadAll(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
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
    bool utf8 = s.compare(0, 3, "\xEF\xBB\xBF") == 0;
    const char* p = s.data() + (utf8 ? 3 : 0);
    int n = static_cast<int>(s.size()) - (utf8 ? 3 : 0);
    UINT cp = utf8 ? CP_UTF8 : CP_ACP;
    int len = n > 0 ? MultiByteToWideChar(cp, 0, p, n, nullptr, 0) : 0;
    std::wstring w(len, L'\0');
    if (len > 0) MultiByteToWideChar(cp, 0, p, n, &w[0], len);
    return w;
}

LoadedConfig ConfigStore::Load() const {
    LoadedConfig r;
    DWORD attr = GetFileAttributesW(m_path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return r;

    std::string raw;
    ConfigStatus st = ReadAll(m_path, raw) ? ParseConfig(Decode(raw), r.zones) : ConfigStatus::Invalid;
    if (st == ConfigStatus::Ok) { r.status = LoadedConfig::Loaded; return r; }
    if (st == ConfigStatus::Legacy) {
        r.status = LoadedConfig::Upgraded;
        r.backup = m_path + L".v1.bak";
        r.rulesLost = LostAllRules(r.zones);
        Box v = VirtualScreen();
        ConvertLegacyCoordinates(r.zones, {v.left, v.top}, static_cast<int>(GetDpiForSystem()));
        // Without a backup the old file stays as it is and is converted again next time.
        if (CopyFileW(m_path.c_str(), r.backup.c_str(), FALSE)) Save(r.zones);
        else r.backup = m_path;
        return r;
    }
    r.status = LoadedConfig::Corrupt;
    r.zones.clear();
    r.backup = m_path + L".corrupt.bak";
    if (!CopyFileW(m_path.c_str(), r.backup.c_str(), FALSE)) r.backup = m_path;
    return r;
}

bool ConfigStore::Save(const std::vector<Zone>& zones) const {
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
