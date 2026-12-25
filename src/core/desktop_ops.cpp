#include "desktop_ops.h"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

static int Mod(int v, int m) { v %= m; return v < 0 ? v + m : v; }
static Pt Middle(const Box& b) { return {(b.left + b.right) / 2, (b.top + b.bottom) / 2}; }

const GridMetrics& GridOf(const DesktopSnapshot& d, Pt p) { return GridAt(d.monitors, d.grid, p); }
const GridMetrics& GridOf(const DesktopSnapshot& d, const Box& area) { return GridOf(d, Middle(area)); }

// True while the cell size in force at the point is still an estimate.
static bool Estimated(const DesktopSnapshot& d, Pt p) {
    for (const GridPart& part : d.monitors) if (part.area.Contains(p)) return !part.exact;
    return !d.gridExact;
}
// Where icons of a zone may go: on one monitor only, because every monitor has a grid of its own.
static ZoneArea AreaOf(const DesktopSnapshot& d, const ScreenInfo& screen, const Box& zone) {
    const Box work = screen.workArea(zone);
    return {screen.contentRect(zone).Clip(work), SnapPhase(d, work)};
}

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
    auto nearest = [](int v, int cell) { v = Mod(v, cell); return v > cell / 2 ? v - cell : v; };
    for (EditedZone& e : edited.Zones()) {
        if (e.original < 0 || e.original >= static_cast<int>(shown.size()) || e.moved == Pt{} || e.moveStep == Pt{}) continue;
        const GridMetrics& g = GridOf(d, e.zone.rect);
        const GridMetrics& old = GridOf(d, shown[e.original].rect);
        if (!g.snap || g.cellW <= 0 || g.cellH <= 0) continue;
        if (g.cellW != old.cellW || g.cellH != old.cellH) continue;  // other cell size: its icons are laid out afresh
        const Pt from = SnapPhase(d, screen.workArea(shown[e.original].rect)), to = SnapPhase(d, screen.workArea(e.zone.rect));
        const Pt shift{nearest(to.x - from.x - e.moved.x, g.cellW), nearest(to.y - from.y - e.moved.y, g.cellH)};
        e.zone.rect = e.zone.rect.Offset(shift.x, shift.y);
        e.moved = {e.moved.x + shift.x, e.moved.y + shift.y};
    }
}

Pt SnapPhase(const DesktopSnapshot& d, const Box& area) {
    const GridMetrics& g = GridOf(d, area);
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
    for (const IconInfo& i : d.icons) {
        int z = ZoneOfIcon(GridOf(d, i.pos), i.pos, zones);
        if (z < 0) continue;
        const GridMetrics& g = GridOf(d, zones[z].rect);
        if (g.snap) steps[z] = {g.cellW, g.cellH};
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
            const GridMetrics& g = GridOf(d, t.second);
            if (std::abs(it->second.x - t.second.x) > g.cellW / 2 || std::abs(it->second.y - t.second.y) > g.cellH / 2)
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
    // Where a monitor's cell size is only estimated, the first pass puts icons there to measure, and a
    // second pass then places everything exactly.
    ActionResult result = ActionResult::Ok;
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<ZoneArea> areas;
        bool estimated = false;
        for (const Zone& z : zones) {
            areas.push_back(AreaOf(d, screen, z.rect));
            estimated |= Estimated(d, Middle(areas.back().content));
        }
        SortPlan plan = PlanSort(zones, areas, d.icons, d.grid, screen.nameLess, d.monitors);
        report.placed = plan.placed;
        report.overflow = plan.overflow;
        for (const IconMove& m : plan.moves) report.before.emplace(d.icons[m.index].id, d.icons[m.index].pos);  // keeps the earliest
        result = Apply(desk, d, plan.moves);
        if (!estimated || result == ActionResult::Failed || !desk.Read(d)) break;
    }
    return result;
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

ActionResult MoveIconsWithZones(IconDesktop& desk, const std::vector<Zone>& shown, const ZoneEditor& edited, const ScreenInfo* screen) {
    std::vector<Pt> delta(shown.size());
    std::vector<Box> target(shown.size());
    bool any = false;
    for (const EditedZone& e : edited.Zones())
        if (e.original >= 0 && e.original < static_cast<int>(shown.size()) && e.moved != Pt{}) {
            delta[e.original] = e.moved;
            target[e.original] = e.zone.rect;
            any = true;
        }
    if (!any) return ActionResult::Ok;

    DesktopSnapshot d;
    if (!desk.Read(d)) return ActionResult::Failed;
    // A zone that went to a monitor with other cells cannot keep its icons' distances: they are laid out again there.
    std::vector<char> relayout(shown.size(), 0);
    if (screen)
        for (size_t z = 0; z < shown.size(); ++z) {
            if (delta[z] == Pt{}) continue;
            const GridMetrics& from = GridOf(d, shown[z].rect);
            const GridMetrics& to = GridOf(d, target[z]);
            relayout[z] = from.cellW != to.cellW || from.cellH != to.cellH;
        }

    std::vector<IconMove> moves;
    std::vector<std::vector<int>> again(shown.size());
    std::vector<Box> blocked;
    for (size_t i = 0; i < d.icons.size(); ++i) {
        // An icon belongs to the topmost zone it is in, even if that one did not move.
        int z = ZoneOfIcon(GridOf(d, d.icons[i].pos), d.icons[i].pos, shown);
        if (z < 0 || delta[z] == Pt{}) {
            blocked.push_back(OccupiedArea(GridOf(d, d.icons[i].pos), d.icons[i].pos));
        } else if (relayout[z]) {
            again[z].push_back(static_cast<int>(i));
        } else {
            const Pt to{d.icons[i].pos.x + delta[z].x, d.icons[i].pos.y + delta[z].y};
            moves.push_back({static_cast<int>(i), to});
            blocked.push_back(OccupiedArea(GridOf(d, to), to));
        }
    }
    // Laid out again in reading order. `order` keeps that order by icon for a second pass.
    std::vector<std::vector<std::wstring>> order(shown.size());
    bool estimated = false;
    for (size_t z = 0; z < shown.size(); ++z) {
        if (again[z].empty()) continue;
        std::sort(again[z].begin(), again[z].end(), [&](int a, int b) {
            const Pt& p = d.icons[a].pos; const Pt& q = d.icons[b].pos;
            return p.y != q.y ? p.y < q.y : p.x < q.x;
        });
        for (int i : again[z]) order[z].push_back(d.icons[i].id);
        estimated |= Estimated(d, Middle(target[z]));
    }
    auto layOut = [&](const DesktopSnapshot& now, std::vector<Box> taken, std::vector<IconMove>& out) {
        std::map<std::wstring, int> index;
        for (size_t i = 0; i < now.icons.size(); ++i) index[now.icons[i].id] = static_cast<int>(i);
        for (size_t z = 0; z < shown.size(); ++z) {
            if (order[z].empty()) continue;
            const GridMetrics& g = GridOf(now, target[z]);
            std::vector<Box> cells = FreeCells(AreaOf(now, *screen, target[z]), g, taken);
            size_t k = 0;
            for (const std::wstring& id : order[z]) {
                auto it = index.find(id);
                if (it == index.end()) continue;  // deleted meanwhile
                const Pt was = now.icons[it->second].pos;
                Pt to{was.x + delta[z].x, was.y + delta[z].y};  // no room left: at least keep it with the zone
                if (&now != &d) to = was;                        // second pass: it already went along
                if (k < cells.size()) {
                    to = {cells[k].left + g.iconOffset.x, cells[k].top + g.iconOffset.y};
                    taken.push_back(cells[k++]);
                }
                if (to != was) out.push_back({it->second, to});
            }
        }
    };
    layOut(d, blocked, moves);
    if (moves.empty()) return ActionResult::Ok;
    if (d.autoArrange) return ActionResult::AutoArrange;
    ActionResult result = Apply(desk, d, moves);
    if (!estimated || result == ActionResult::Failed) return result;

    // The target monitor had no icons to measure its cells by. Now it has: lay them out once more.
    DesktopSnapshot now;
    if (!desk.Read(now)) return result;
    std::set<std::wstring> ours;
    for (const auto& ids : order) ours.insert(ids.begin(), ids.end());
    std::vector<Box> taken;
    for (const IconInfo& i : now.icons)
        if (!ours.count(i.id)) taken.push_back(OccupiedArea(GridOf(now, i.pos), i.pos));
    std::vector<IconMove> second;
    layOut(now, taken, second);
    return second.empty() ? ActionResult::Ok : Apply(desk, now, second);
}
