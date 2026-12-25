#include "app_logic.h"
#include "ui_text.h"
#include <algorithm>

Summary SortSummary(ActionResult result, const SortReport& r, const std::vector<Zone>& zones) {
    if (result == ActionResult::AutoArrange) return {};  // the caller asks the user instead
    if (result == ActionResult::Failed) return {T(S::SortFailed), Level::Error};

    std::wstring extra;
    for (size_t i = 0; i < r.overflow.size() && i < zones.size(); ++i)
        if (r.overflow[i] > 0) extra += L"\n" + Format(S::SortOverflow, {zones[i].name, std::to_wstring(r.overflow[i])});
    if (r.placed == 0 && extra.empty()) return {T(S::SortNothing), Level::Info};
    if (result == ActionResult::Misplaced) extra += std::wstring(L"\n") + T(S::SortPartial);
    return {Format(S::SortDone, {std::to_wstring(r.placed)}) + extra, extra.empty() ? Level::Info : Level::Warning};
}

Summary UndoSummary(ActionResult result, int restored) {
    if (result == ActionResult::AutoArrange) return {T(S::UndoAutoArrange), Level::Warning};
    if (result == ActionResult::Failed) return {T(S::UndoFailed), Level::Error};
    std::wstring text = Format(S::UndoDone, {std::to_wstring(restored)});
    if (result == ActionResult::Misplaced) return {text + L"\n" + T(S::SortPartial), Level::Warning};
    return {text, Level::Info};
}

Summary MoveSummary(ActionResult result) {
    switch (result) {
    case ActionResult::AutoArrange: return {T(S::MoveSkipped), Level::Warning};
    case ActionResult::Failed:      return {T(S::MoveFailed), Level::Error};
    case ActionResult::Misplaced:   return {T(S::SortPartial), Level::Warning};
    default:                        return {};
    }
}

std::vector<Zone> MakeDefaultZones(const Box& w, int dpi) {
    auto scale = [dpi](int v) { return static_cast<int>(static_cast<long long>(v) * dpi / 96); };
    const int gap = scale(24);
    const int width  = std::max(60, std::min(scale(340), w.Width() - 2 * gap));
    const int height = std::max(60, std::min(scale(300), (w.Height() - 3 * gap) / 2));
    Zone docs, media;
    docs.rect = {w.right - gap - width, w.top + gap, w.right - gap, w.top + gap + height};
    docs.name = T(S::DefaultDocs);
    docs.color = 0x966432;  // RGB(50, 100, 150)
    docs.rules = ParseRules(L".pdf, .doc, .docx, .xls, .xlsx, .ppt, .pptx, .txt");
    media.rect = docs.rect.Offset(0, height + gap);
    media.name = T(S::DefaultMedia);
    media.color = 0x326496;  // RGB(150, 100, 50)
    media.rules = ParseRules(L".jpg, .jpeg, .png, .gif, .mp4, .mp3");
    return {docs, media};
}

std::wstring DiagnosticsText(const Diagnostics& d) {
    auto n = [](int v) { return std::to_wstring(v); };
    auto box = [&](const Box& b) { return n(b.left) + L"," + n(b.top) + L" " + n(b.Width()) + L"x" + n(b.Height()); };
    auto grid = [&](const GridMetrics& g) {
        return L"cell " + n(g.cellW) + L"x" + n(g.cellH) + L", icon at " + n(g.iconOffset.x) + L"," + n(g.iconOffset.y);
    };
    std::wstring t = L"DesktopOrg " + d.version + L"\r\nWindows " + d.windows + L", language " + d.language +
                     L"\r\nSettings: " + d.config + L", start with Windows " + (d.autostart ? L"on" : L"off") +
                     L"\r\nZones: " + (d.visible ? (d.behindIcons ? L"behind the icons" : L"OVER the icons (fallback)") : L"hidden");
    for (size_t k = 0; k + 8 < d.monitors.size(); k += 9) {
        const int* m = &d.monitors[k];
        t += L"\r\nMonitor " + n(int(k / 9) + 1) + L": " + box({m[0], m[1], m[2], m[3]}) + L", work area " + box({m[4], m[5], m[6], m[7]}) +
             L", " + n(m[8] * 100 / 96) + L"%";
    }
    if (!d.desktopRead) {
        t += L"\r\nDesktop: could NOT be read";
    } else {
        t += L"\r\nDesktop: " + n(int(d.desktop.icons.size())) + L" icons, align to grid " + (d.desktop.grid.snap ? L"on" : L"off") +
             L", auto arrange " + (d.desktop.autoArrange ? L"on" : L"off") + L", window claims " + n(d.listDpi * 100 / 96) + L"%" +
             L"\r\n  grid: " + grid(d.desktop.grid);
        for (const GridPart& p : d.desktop.monitors)
            t += L"\r\n  grid at " + box(p.area) + L": " + grid(p.grid) + (p.exact ? L"" : L" (estimated)");
    }
    for (size_t z = 0; z < d.zones.size(); ++z) {
        int inside = 0;
        if (d.desktopRead)
            for (const IconInfo& i : d.desktop.icons) inside += ZoneOfIcon(GridOf(d.desktop, i.pos), i.pos, d.zones) == int(z);
        t += L"\r\nZone " + n(int(z) + 1) + L": " + box(d.zones[z].rect) + L", " + n(int(d.zones[z].rules.size())) + L" rules, " +
             n(inside) + L" icons";
    }
    return t + L"\r\n";
}
