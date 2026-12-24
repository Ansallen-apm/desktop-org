#include "actions.h"
#include "screen.h"
#include <cstdlib>

static bool NameLessWindows(const std::wstring& a, const std::wstring& b) {
    return CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS,
                           a.c_str(), -1, b.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
}

// Positions icons and checks the result. Explorer may bump an icon whose target was still occupied
// while the batch was running, so stragglers get a second attempt.
static ActionResult Apply(const DesktopView& view, const DesktopIcons& d, std::vector<IconMove> moves) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!view.Position(d, moves)) return ActionResult::Failed;
        DesktopIcons now;
        if (!view.Read(now)) return ActionResult::Failed;
        IconPositions at;
        for (const IconInfo& i : now.icons) at[i.id] = i.pos;
        std::vector<IconMove> wrong;
        for (const IconMove& m : moves) {
            auto it = at.find(d.icons[m.index].id);
            if (it == at.end()) continue;  // deleted meanwhile
            if (std::abs(it->second.x - m.to.x) > d.grid.cellW / 2 || std::abs(it->second.y - m.to.y) > d.grid.cellH / 2)
                wrong.push_back(m);
        }
        if (wrong.empty()) return ActionResult::Ok;
        moves = wrong;
    }
    return ActionResult::Misplaced;
}

ActionResult SortDesktop(const std::vector<Zone>& zones, bool disableAutoArrange, SortReport& report) {
    report = SortReport();
    DesktopView view;
    DesktopIcons d;
    if (!view.Connect() || !view.Read(d)) return ActionResult::Failed;
    if (d.autoArrange) {
        if (!disableAutoArrange) return ActionResult::AutoArrange;
        if (!view.SetAutoArrange(false) || !view.Read(d)) return ActionResult::Failed;
    }
    std::vector<Box> areas;
    for (const Zone& z : zones) areas.push_back(ContentRect(z.rect));
    SortPlan plan = PlanSort(zones, areas, d.icons, d.grid, NameLessWindows);
    report.placed = plan.placed;
    report.overflow = plan.overflow;
    for (const IconMove& m : plan.moves) report.before[d.icons[m.index].id] = d.icons[m.index].pos;
    return Apply(view, d, plan.moves);
}

ActionResult RestoreIcons(const IconPositions& positions, int& restored) {
    restored = 0;
    DesktopView view;
    DesktopIcons d;
    if (!view.Connect() || !view.Read(d)) return ActionResult::Failed;
    if (d.autoArrange) return ActionResult::AutoArrange;
    std::vector<IconMove> moves;
    for (size_t i = 0; i < d.icons.size(); ++i) {
        auto it = positions.find(d.icons[i].id);
        if (it != positions.end()) moves.push_back({static_cast<int>(i), it->second});
    }
    restored = static_cast<int>(moves.size());
    return Apply(view, d, moves);
}

ActionResult MoveIconsWithZones(const std::vector<Zone>& shown, const ZoneEditor& edited) {
    bool any = false;
    for (const EditedZone& e : edited.Zones()) any |= e.original >= 0 && e.moved != Pt{};
    if (!any) return ActionResult::Ok;

    DesktopView view;
    DesktopIcons d;
    if (!view.Connect() || !view.Read(d)) return ActionResult::Failed;
    std::vector<IconMove> moves;
    for (size_t i = 0; i < d.icons.size(); ++i) {
        // An icon belongs to the topmost zone it was in, even if that one did not move.
        for (int z = static_cast<int>(shown.size()) - 1; z >= 0; --z) {
            if (!IconInBox(d.grid, d.icons[i].pos, shown[z].rect)) continue;
            for (const EditedZone& e : edited.Zones())
                if (e.original == z && e.moved != Pt{})
                    moves.push_back({static_cast<int>(i), Pt{d.icons[i].pos.x + e.moved.x, d.icons[i].pos.y + e.moved.y}});
            break;
        }
    }
    if (moves.empty()) return ActionResult::Ok;
    if (d.autoArrange) return ActionResult::AutoArrange;
    return Apply(view, d, moves);
}
