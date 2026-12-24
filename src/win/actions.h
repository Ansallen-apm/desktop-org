// The operations behind the menu commands, without any UI.
#pragma once
#include "desktop_view.h"
#include "zone_editor.h"
#include <map>

using IconPositions = std::map<std::wstring, Pt>;  // by full path

enum class ActionResult { Ok, Failed, AutoArrange, Misplaced };

struct SortReport {
    int              placed = 0;
    std::vector<int> overflow;
    IconPositions    before;  // previous position of every icon that was moved
};

// AutoArrange is returned, with nothing changed, unless disableAutoArrange is set.
ActionResult SortDesktop(const std::vector<Zone>& shownZones, bool disableAutoArrange, SortReport& report);
ActionResult RestoreIcons(const IconPositions& positions, int& restored);
// Moves icons along with zones dragged in edit mode; `shown` is the list editing started from.
ActionResult MoveIconsWithZones(const std::vector<Zone>& shown, const ZoneEditor& edited);
