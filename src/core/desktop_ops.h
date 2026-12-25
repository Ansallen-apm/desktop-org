// Sorting, undo and moving icons with their zone, written against an abstract desktop so it can be tested.
#pragma once
#include "sort_planner.h"
#include "zone_editor.h"
#include <map>

struct DesktopSnapshot {
    std::vector<IconInfo> icons;
    GridMetrics           grid;       // of the primary monitor, and of any place no part covers
    bool                  gridExact = true;  // false while the cell size of `grid` is only an estimate
    std::vector<GridPart> monitors;   // per monitor, where they differ
    bool                  autoArrange = false;
};
const GridMetrics& GridOf(const DesktopSnapshot& d, Pt p);
const GridMetrics& GridOf(const DesktopSnapshot& d, const Box& area);  // at its centre

class IconDesktop {
public:
    virtual ~IconDesktop() = default;
    virtual bool Read(DesktopSnapshot& out) = 0;
    virtual bool SetAutoArrange(bool on) = 0;
    // IconMove::index refers to the snapshot of the latest successful Read.
    virtual bool Position(const std::vector<IconMove>& moves) = 0;
    // Where the given icons of the latest Read are now; found[k] = 0 for one that no longer exists.
    // Much cheaper than reading the whole desktop again.
    virtual bool Locate(const std::vector<int>& indices, std::vector<Pt>& at, std::vector<char>& found) = 0;
};

// What the operations need to know about monitors.
struct ScreenInfo {
    std::function<Box(const Box& zone)> contentRect;  // area of a zone icons may use
    std::function<Box(const Box& zone)> workArea;     // work area of the monitor showing the zone
    NameLess                            nameLess = NaturalLess;
};

using IconPositions = std::map<std::wstring, Pt>;  // by IconInfo::id

enum class ActionResult { Ok, Failed, AutoArrange, Misplaced };

struct SortReport {
    int              placed = 0;
    std::vector<int> overflow;
    IconPositions    before;  // previous position of every icon that was moved
};

// Where the desktop's snap grid starts inside a work area, modulo the cell size. Explorer does not
// expose it: icons already there show it, otherwise the work area's corner is assumed.
Pt SnapPhase(const DesktopSnapshot& d, const Box& workArea);
// Explorer reports the grid spacing in real pixels on some Windows versions and for 100% scaling on
// others. Icons on the snap grid lie whole cells apart: returns the candidate spacing that fits their
// coordinates best, the earliest one on a tie. Candidates that are not positive are ignored.
int FitSpacing(const std::vector<int>& candidates, const std::vector<int>& coordinates);
// Each monitor's snap grid starts at its own corner. A zone dragged, with icons, to another monitor is
// shifted by up to half a cell (and so is the distance its icons travel) so that they land on the new
// grid in the same places inside the zone. Call before using the editor's result.
void AlignMovedZones(const DesktopSnapshot& d, const std::vector<Zone>& shown, const ScreenInfo& screen, ZoneEditor& edited);
// Topmost zone containing the icon, or -1.
int ZoneOfIcon(const GridMetrics& g, Pt iconPos, const std::vector<Zone>& zones);
// Per zone: the distance it should move in steps of, so that its icons stay on the snap grid.
std::vector<Pt> MoveSteps(const DesktopSnapshot& d, const std::vector<Zone>& zones);

// AutoArrange is returned, with nothing changed, unless disableAutoArrange is set.
ActionResult SortDesktop(IconDesktop& desk, const std::vector<Zone>& shownZones, const ScreenInfo& screen,
                         bool disableAutoArrange, SortReport& report);
ActionResult RestoreIcons(IconDesktop& desk, const IconPositions& positions, int& restored);
// Moves icons along with zones dragged in edit mode; `shown` is the list editing started from.
// screen: needed to rearrange the icons of a zone that moved to a monitor with a different grid, where
// they cannot simply keep their distances.
ActionResult MoveIconsWithZones(IconDesktop& desk, const std::vector<Zone>& shown, const ZoneEditor& edited,
                                const ScreenInfo* screen = nullptr);
