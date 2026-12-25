// Loads and saves config.ini (UTF-8). Also reads the ANSI file written by v1.0.
#pragma once
#include "win.h"

struct LoadedConfig {
    enum Status { Missing, Loaded, Upgraded, Corrupt, Unreadable } status = Missing;
    std::vector<Zone> zones;
    std::wstring      backup;         // set for Upgraded and Corrupt
    bool              rulesLost = false;
    int               skipped = 0;    // zones of a Loaded file that could not be read; backup is set then
};

class ConfigStore {
public:
    explicit ConfigStore(std::wstring path) : m_path(std::move(path)) {}
    static std::wstring DefaultPath();  // %APPDATA%\DesktopOrg\config.ini

    const std::wstring& Path() const { return m_path; }
    LoadedConfig Load() const;
    // Replaces the file atomically. Refused after a load that could neither read nor back up the file.
    bool Save(const std::vector<Zone>& zones) const;

private:
    std::wstring m_path;
    mutable bool m_keepFile = false;
};
