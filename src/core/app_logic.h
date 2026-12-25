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

// Two starter zones on the right of the work area: Windows puts new icons on the left.
std::vector<Zone> MakeDefaultZones(const Box& workArea, int dpi);
