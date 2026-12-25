// Decisions of the application that need no window: result messages and the first-run zones.
#pragma once
#include "desktop_ops.h"

enum class Level { Info, Warning, Error };
struct Summary {
    std::wstring text;  // empty = nothing to tell the user
    Level        level = Level::Info;
};

Summary SortSummary(ActionResult result, const SortReport& report, const std::vector<Zone>& zones);
Summary UndoSummary(ActionResult result, int restored);
Summary MoveSummary(ActionResult result);

// What a problem report needs to say about the machine. Holds no file names and no zone names.
struct Diagnostics {
    std::wstring version, windows, language, config;
    std::vector<int> monitors;      // 9 numbers each: rectangle, work area, DPI
    bool desktopRead = false;
    DesktopSnapshot desktop;
    int  listDpi = 0;               // scaling the desktop window claims
    std::vector<Zone> zones;
    bool visible = true, behindIcons = true, autostart = false;
};
std::wstring DiagnosticsText(const Diagnostics& d);

// Two starter zones on the right of the work area: Windows puts new icons on the left.
std::vector<Zone> MakeDefaultZones(const Box& workArea, int dpi);
