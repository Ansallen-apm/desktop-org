#include "desktop_ops.h"
#include <algorithm>
#include <cstdlib>
#include <cstdlib>
#include <utility>

static int Mod(int v, int m) { v %= m; return v < 0 ? v + m : v; }

int FitSpacing(const std::vector<int>& candidates, const std::vector<int>& coordinates) {
    // Distances between neighbouring rows or columns: whole cells, except the one step from one
    // monitor to the next, whose grids start independently.
    std::vector<int> at = coordinates;
    std::sort(at.begin(), at.end());
    at.erase(std::unique(at.begin(), at.end()), at.end());
    int best = 0;
    long long bestMisfit = 0;
    for (int cell : candidates) {
        if (cell <= 0) continue;
        long long misfit = 0;
        for (size_t i = 1; i < at.size(); ++i) {
            int r = Mod(at[i] - at[i - 1], cell);
            misfit += std::min(r, cell - r);
        }
        if (best == 0 || misfit < bestMisfit) { best = cell; bestMisfit = misfit; }
    }
    return best;
}

void AlignMovedZones(const DesktopSnapshot& d, const std::vector<Zone>& shown, const ScreenInfo& screen, ZoneEditor& edited) {
    const GridMetrics& g = d.grid;
    if (!g.snap || g.cellW <= 0 || g.cellH <= 0) return;
    auto nearest = [](int v, int cell) { v = Mod(v, cell); return v > cell / 2 ? v - cell : v; };
    for (EditedZone& e : edited.Zones()) {
        if (e.original < 0 || e.original >= static_cast<int>(shown.size()) || e.moved == Pt{} || e.moveStep == Pt{}) continue;
        const Pt from = SnapPhase(d, screen.workArea(shown[e.original].rect)), to = SnapPhase(d, screen.workArea(e.zone.rect));
        const Pt shift{nearest(to.x - from.x - e.moved.x, g.cellW), nearest(to.y - from.y - e.moved.y, g.cellH)};
        e.zone.rect = e.zone.rect.Offset(shift.x, shift.y);
        e.moved = {e.moved.x + shift.x, e.moved.y + shift.y};
    }
}

Pt SnapPhase(const DesktopSnapshot& d, const Box& area) {
    const GridMetrics& g = d.grid;
    if (g.cellW <= 0 || g.cellH <= 0) return {};
    std::map<int, int> xs, ys;
    for (const IconInfo& i : d.icons) {
        if (!IconInBox(g, i.pos, area)) continue;
        Box c = IconCell(g, i.pos);
        ++xs[Mod(c.left, g.cellW)];
        ++ys[Mod(c.top, g.cellH)];
    }
    auto common = [](const std::map<int, int>& m, int fallback) {
        int best = fallback, n = 0;
        for (const auto& e : m) if (e.second > n) { best = e.first; n = e.second; }
        return best;
    };
    return {common(xs, Mod(area.left, g.cellW)), common(ys, Mod(area.top, g.cellH))};
}

int ZoneOfIcon(const GridMetrics& g, Pt pos, const std::vector<Zone>& zones) {
    for (int z = static_cast<int>(zones.size()) - 1; z >= 0; --z)
        if (IconInBox(g, pos, zones[z].rect)) return z;
    return -1;
}

std::vector<Pt> MoveSteps(const DesktopSnapshot& d, const std::vector<Zone>& zones) {
    std::vector<Pt> steps(zones.size());
    if (!d.grid.snap) return steps;
    for (const IconInfo& i : d.icons) {
        int z = ZoneOfIcon(d.grid, i.pos, zones);
        if (z >= 0) steps[z] = {d.grid.cellW, d.grid.cellH};
    }
    return steps;
}

// Positions icons and checks the result. Explorer may bump an icon whose target was still occupied
// while the batch was running, so stragglers get a second attempt.
static ActionResult Apply(IconDesktop& desk, DesktopSnapshot d, const std::vector<IconMove>& moves) {
    if (moves.empty()) return ActionResult::Ok;
    std::vector<std::pair<std::wstring, Pt>> targets;
    for (const IconMove& m : moves) targets.push_back({d.icons[m.index].id, m.to});

    for (int attempt = 0; attempt < 2; ++attempt) {
        std::map<std::wstring, int> index;
        for (size_t i = 0; i < d.icons.size(); ++i) index[d.icons[i].id] = static_cast<int>(i);
        std::vector<IconMove> batch;
        for (const auto& t : targets) {
            auto it = index.find(t.first);
            if (it != index.end()) batch.push_back({it->second, t.second});  // else deleted meanwhile
        }
        if (batch.empty()) return ActionResult::Ok;
        if (!desk.Position(batch) || !desk.Read(d)) return ActionResult::Failed;

        IconPositions at;
        for (const IconInfo& i : d.icons) at[i.id] = i.pos;
        std::vector<std::pair<std::wstring, Pt>> wrong;
        for (const auto& t : targets) {
            auto it = at.find(t.first);
            if (it == at.end()) continue;
            if (std::abs(it->second.x - t.second.x) > d.grid.cellW / 2 || std::abs(it->second.y - t.second.y) > d.grid.cellH / 2)
                wrong.push_back(t);
        }
        if (wrong.empty()) return ActionResult::Ok;
        targets = wrong;
    }
    return ActionResult::Misplaced;
}

ActionResult SortDesktop(IconDesktop& desk, const std::vector<Zone>& zones, const ScreenInfo& screen,
                         bool disableAutoArrange, SortReport& report) {
    report = SortReport();
    DesktopSnapshot d;
    if (!desk.Read(d)) return ActionResult::Failed;
    if (d.autoArrange) {
        if (!disableAutoArrange) return ActionResult::AutoArrange;
        if (!desk.SetAutoArrange(false) || !desk.Read(d) || d.autoArrange) return ActionResult::Failed;
    }
    std::vector<ZoneArea> areas;
    for (const Zone& z : zones) areas.push_back({screen.contentRect(z.rect), SnapPhase(d, screen.workArea(z.rect))});
    SortPlan plan = PlanSort(zones, areas, d.icons, d.grid, screen.nameLess);
    report.placed = plan.placed;
    report.overflow = plan.overflow;
    for (const IconMove& m : plan.moves) report.before[d.icons[m.index].id] = d.icons[m.index].pos;
    return Apply(desk, d, plan.moves);
}

ActionResult RestoreIcons(IconDesktop& desk, const IconPositions& positions, int& restored) {
    restored = 0;
    DesktopSnapshot d;
    if (!desk.Read(d)) return ActionResult::Failed;
    if (d.autoArrange) return ActionResult::AutoArrange;
    std::vector<IconMove> moves;
    for (size_t i = 0; i < d.icons.size(); ++i) {
        auto it = positions.find(d.icons[i].id);
        if (it != positions.end()) moves.push_back({static_cast<int>(i), it->second});
    }
    restored = static_cast<int>(moves.size());
    return Apply(desk, d, moves);
}

ActionResult MoveIconsWithZones(IconDesktop& desk, const std::vector<Zone>& shown, const ZoneEditor& edited) {
    std::vector<Pt> delta(shown.size());
    bool any = false;
    for (const EditedZone& e : edited.Zones())
        if (e.original >= 0 && e.original < static_cast<int>(shown.size()) && e.moved != Pt{}) {
            delta[e.original] = e.moved;
            any = true;
        }
    if (!any) return ActionResult::Ok;

    DesktopSnapshot d;
    if (!desk.Read(d)) return ActionResult::Failed;
    std::vector<IconMove> moves;
    for (size_t i = 0; i < d.icons.size(); ++i) {
        // An icon belongs to the topmost zone it is in, even if that one did not move.
        int z = ZoneOfIcon(d.grid, d.icons[i].pos, shown);
        if (z >= 0 && delta[z] != Pt{})
            moves.push_back({static_cast<int>(i), Pt{d.icons[i].pos.x + delta[z].x, d.icons[i].pos.y + delta[z].y}});
    }
    if (moves.empty()) return ActionResult::Ok;
    if (d.autoArrange) return ActionResult::AutoArrange;
    return Apply(desk, d, moves);
}
