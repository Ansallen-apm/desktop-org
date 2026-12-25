// Decides where icons go. Pure function of its inputs: no Windows calls, no side effects.
#pragma once
#include "rules.h"
#include <functional>

struct IconInfo {
    std::wstring id;    // full path; stable identity
    std::wstring name;  // real file name including extension
    ItemKind     kind = ItemKind::File;
    Pt           pos;   // top-left of the icon image, screen pixels
};

struct GridMetrics {
    int  cellW = 75, cellH = 100;
    Pt   iconOffset;     // icon image position inside its cell
    bool snap = false;   // desktop "align to grid" is on
};

// Windows 11 lays desktop icons out per monitor, each with the cell and icon size of its own scaling.
struct GridPart {
    Box         area;          // the monitor
    GridMetrics grid;
    bool        exact = true;  // false while the cell size is only an estimate (no icons there to measure)
};
// The grid in force at a point: that of the part containing it, else the base grid.
const GridMetrics& GridAt(const std::vector<GridPart>& parts, const GridMetrics& base, Pt p);

struct ZoneArea {
    Box content;    // where icons may go (title excluded)
    Pt  snapPhase;  // grid origin modulo cell size on the zone's monitor, used when snap is on
};

struct IconMove { int index; Pt to; };

struct SortPlan {
    std::vector<IconMove> moves;     // only icons whose position really changes
    int                   placed = 0;
    std::vector<int>      overflow;  // per zone: how many icons did not fit
};

using NameLess = std::function<bool(const std::wstring&, const std::wstring&)>;

// Case-insensitive, with digit runs compared by value ("file2" < "file10").
bool NaturalLess(const std::wstring& a, const std::wstring& b);

Box  IconCell(const GridMetrics& g, Pt iconPos);
// The area of a cell that must stay free; slightly smaller than the cell to tolerate rounding.
Box  OccupiedArea(const GridMetrics& g, Pt iconPos);
bool IconInBox(const GridMetrics& g, Pt iconPos, const Box& box);

// areas[i] belongs to zones[i].
SortPlan PlanSort(const std::vector<Zone>& zones, const std::vector<ZoneArea>& areas,
                  const std::vector<IconInfo>& icons, const GridMetrics& grid,
                  const NameLess& nameLess = NaturalLess, const std::vector<GridPart>& parts = {});
// Cells of the area that no blocked box touches, row by row.
std::vector<Box> FreeCells(const ZoneArea& area, const GridMetrics& grid, const std::vector<Box>& blocked);
