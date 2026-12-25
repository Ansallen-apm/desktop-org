#include "sort_planner.h"
#include <algorithm>

static bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

bool NaturalLess(const std::wstring& a0, const std::wstring& b0) {
    const std::wstring a = ToLower(a0), b = ToLower(b0);
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (IsDigit(a[i]) && IsDigit(b[j])) {
            while (i < a.size() && a[i] == L'0') ++i;
            while (j < b.size() && b[j] == L'0') ++j;
            size_t ie = i, je = j;
            while (ie < a.size() && IsDigit(a[ie])) ++ie;
            while (je < b.size() && IsDigit(b[je])) ++je;
            if (ie - i != je - j) return ie - i < je - j;
            int c = a.compare(i, ie - i, b, j, je - j);
            if (c != 0) return c < 0;
            i = ie; j = je;
        } else {
            if (a[i] != b[j]) return a[i] < b[j];
            ++i; ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

Box IconCell(const GridMetrics& g, Pt p) {
    int l = p.x - g.iconOffset.x, t = p.y - g.iconOffset.y;
    return {l, t, l + g.cellW, t + g.cellH};
}

Box OccupiedArea(const GridMetrics& g, Pt p) {
    Box c = IconCell(g, p);
    int mx = g.cellW / 10, my = g.cellH / 10;
    return {c.left + mx, c.top + my, c.right - mx, c.bottom - my};
}

bool IconInBox(const GridMetrics& g, Pt p, const Box& box) {
    Box c = IconCell(g, p);
    return box.Contains(Pt{c.left + g.cellW / 2, c.top + g.cellH / 2});
}

// Smallest value >= v that is congruent to phase modulo step.
static int AlignUp(int v, int phase, int step) {
    int m = (v - phase) % step;
    if (m < 0) m += step;
    return m == 0 ? v : v + step - m;
}

const GridMetrics& GridAt(const std::vector<GridPart>& parts, const GridMetrics& base, Pt p) {
    for (const GridPart& part : parts) if (part.area.Contains(p)) return part.grid;
    return base;
}

std::vector<Box> FreeCells(const ZoneArea& za, const GridMetrics& g, const std::vector<Box>& blocked) {
    std::vector<Box> cells;
    if (g.cellW <= 0 || g.cellH <= 0) return cells;
    const Box& area = za.content;
    int x0 = g.snap ? AlignUp(area.left, za.snapPhase.x, g.cellW) : area.left;
    int y0 = g.snap ? AlignUp(area.top,  za.snapPhase.y, g.cellH) : area.top;
    for (int y = y0; y + g.cellH <= area.bottom; y += g.cellH)
        for (int x = x0; x + g.cellW <= area.right; x += g.cellW) {
            Box c{x, y, x + g.cellW, y + g.cellH};
            if (std::none_of(blocked.begin(), blocked.end(), [&](const Box& b) { return b.Intersects(c); }))
                cells.push_back(c);
        }
    return cells;
}

SortPlan PlanSort(const std::vector<Zone>& zones, const std::vector<ZoneArea>& areas,
                  const std::vector<IconInfo>& icons, const GridMetrics& g, const NameLess& nameLess,
                  const std::vector<GridPart>& parts) {
    SortPlan plan;
    plan.overflow.assign(zones.size(), 0);
    if (g.cellW <= 0 || g.cellH <= 0 || areas.size() != zones.size()) return plan;

    const int n = static_cast<int>(icons.size());
    auto at = [&](Pt p) -> const GridMetrics& { return GridAt(parts, g, p); };
    std::vector<const GridMetrics*> zoneGrid;
    for (const ZoneArea& a : areas) zoneGrid.push_back(&at({(a.content.left + a.content.right) / 2, (a.content.top + a.content.bottom) / 2}));
    std::vector<std::wstring> ext(n);
    std::vector<int> rank(n, 2);
    std::vector<std::vector<int>> members(zones.size());
    std::vector<char> stays(n, 1);
    for (int i = 0; i < n; ++i) {
        ext[i] = icons[i].kind == ItemKind::Folder ? L"" : GetExtension(icons[i].name);
        if (icons[i].kind == ItemKind::Folder) rank[i] = 0;
        else if (IsShortcutExtension(ext[i]))  rank[i] = 1;
        int z = FindTargetZone(zones, icons[i].kind, icons[i].name);
        if (z >= 0) { members[z].push_back(i); stays[i] = 0; }
    }

    auto before = [&](int a, int b) {
        if (rank[a] != rank[b]) return rank[a] < rank[b];
        if (rank[a] == 2 && ext[a] != ext[b]) return ext[a] < ext[b];
        if (nameLess(icons[a].name, icons[b].name)) return true;
        if (nameLess(icons[b].name, icons[a].name)) return false;
        return icons[a].id < icons[b].id;
    };
    for (size_t z = 0; z < zones.size(); ++z) {
        std::sort(members[z].begin(), members[z].end(), before);
        // When space runs out, icons already holding a cell of the zone keep priority, then those merely
        // inside its outline (on the title, say), then the rest. Whoever has to stay out then blocks no cell;
        // otherwise each one left out would cost another its place.
        auto holdsCell = [&](int i) { return areas[z].content.Contains(IconCell(at(icons[i].pos), icons[i].pos)); };
        auto inside = [&](int i) { return IconInBox(at(icons[i].pos), icons[i].pos, zones[z].rect); };
        std::stable_partition(members[z].begin(), members[z].end(), inside);
        std::stable_partition(members[z].begin(), members[z].end(), holdsCell);
    }

    // An icon that does not fit stays put and becomes an obstacle, which can cost further cells.
    // `stays` only ever grows, so this terminates after at most n + 1 rounds.
    std::vector<IconMove> placed;
    for (bool changed = true; changed;) {
        changed = false;
        placed.clear();
        std::vector<Box> blocked;
        for (int i = 0; i < n; ++i)
            if (stays[i]) blocked.push_back(OccupiedArea(at(icons[i].pos), icons[i].pos));

        for (size_t z = 0; z < zones.size(); ++z) {
            std::vector<int> want;
            for (int i : members[z]) if (!stays[i]) want.push_back(i);
            std::vector<Box> cells = FreeCells(areas[z], *zoneGrid[z], blocked);
            if (want.size() > cells.size()) {
                for (size_t k = cells.size(); k < want.size(); ++k) stays[want[k]] = 1;
                want.resize(cells.size());
                changed = true;
            }
            std::sort(want.begin(), want.end(), before);
            for (size_t k = 0; k < want.size(); ++k) {
                placed.push_back({want[k], Pt{cells[k].left + zoneGrid[z]->iconOffset.x, cells[k].top + zoneGrid[z]->iconOffset.y}});
                blocked.push_back(cells[k]);  // zones may overlap each other
            }
        }
    }

    plan.placed = static_cast<int>(placed.size());
    for (size_t z = 0; z < zones.size(); ++z)
        for (int i : members[z]) plan.overflow[z] += stays[i];
    for (const IconMove& m : placed)
        if (icons[m.index].pos != m.to) plan.moves.push_back(m);
    return plan;
}
