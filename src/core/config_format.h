// Text format of config.ini. File access lives in src/win/config_store.
#pragma once
#include "model.h"

enum class ConfigStatus { Ok, Legacy, Invalid };  // Legacy = written by v1.0 or earlier

std::wstring SerializeConfig(const std::vector<Zone>& zones);
// skipped: how many listed zones were missing or unusable and left out.
ConfigStatus ParseConfig(const std::wstring& text, std::vector<Zone>& zones, int* skipped = nullptr);

// Used when upgrading: old files stored 96-DPI pixels relative to the virtual screen's top-left corner.
void ConvertLegacyCoordinates(std::vector<Zone>& zones, Pt virtualOrigin, int dpi);
// v1.0 dropped every rule on save; true when the file looks like a victim of that bug.
bool LostAllRules(const std::vector<Zone>& zones);
