// Loads and saves config.ini (UTF-8). Also reads the ANSI file written by v1.0.
#pragma once
#include "win.h"

struct LoadedConfig {
    enum Status { Missing, Loaded, Upgraded, Corrupt } status = Missing;
    std::vector<Zone> zones;
    std::wstring      backup;         // set for Upgraded and Corrupt
    bool              rulesLost = false;
};

class ConfigStore {
public:
    explicit ConfigStore(std::wstring path) : m_path(std::move(path)) {}
    static std::wstring DefaultPath();  // %APPDATA%\DesktopOrg\config.ini

    const std::wstring& Path() const { return m_path; }
    LoadedConfig Load() const;
    bool Save(const std::vector<Zone>& zones) const;  // replaces the file atomically

private:
    std::wstring m_path;
};
