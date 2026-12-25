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
    if (result == ActionResult::Failed || result == ActionResult::AutoArrange) return {T(S::UndoFailed), Level::Error};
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
