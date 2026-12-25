#include "zone_editor.h"
#include <algorithm>

ZoneEditor::ZoneEditor(const std::vector<Zone>& shown) {
    for (size_t i = 0; i < shown.size(); ++i) {
        EditedZone e;
        e.zone = shown[i];
        e.original = static_cast<int>(i);
        m_zones.push_back(e);
    }
}

int ZoneEditor::HitTest(Pt p, int margin, int* edges) const {
    if (edges) *edges = 0;
    for (int i = static_cast<int>(m_zones.size()) - 1; i >= 0; --i) {
        const Box& r = m_zones[i].zone.rect;
        if (!r.Contains(p)) continue;
        if (edges) {
            if (p.x - r.left < margin)        *edges |= EdgeLeft;
            else if (r.right - p.x <= margin) *edges |= EdgeRight;
            if (p.y - r.top < margin)          *edges |= EdgeTop;
            else if (r.bottom - p.y <= margin) *edges |= EdgeBottom;
        }
        return i;
    }
    return -1;
}

Box ZoneEditor::DragCreate(Pt a, Pt b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
}

Box ZoneEditor::DragResize(const Box& o, int edges, int dx, int dy, int minSize) {
    Box r = o;  // the dragged edge stops at the minimum size; the opposite edge never moves
    if (edges & EdgeLeft)   r.left   = std::min(o.left + dx, o.right - minSize);
    if (edges & EdgeRight)  r.right  = std::max(o.right + dx, o.left + minSize);
    if (edges & EdgeTop)    r.top    = std::min(o.top + dy, o.bottom - minSize);
    if (edges & EdgeBottom) r.bottom = std::max(o.bottom + dy, o.top + minSize);
    return r;
}

static int RoundTo(int v, int step) {
    if (step <= 0) return v;
    return (v >= 0 ? v + step / 2 : v - step / 2) / step * step;
}

Pt ZoneEditor::SnappedMove(int i, int dx, int dy) const {
    const Pt& s = m_zones[i].moveStep;
    return {RoundTo(dx, s.x), RoundTo(dy, s.y)};
}

std::vector<RuleConflict> ZoneEditor::Conflicts(int i, const std::vector<std::wstring>& rules) const {
    std::vector<RuleConflict> out;
    for (const auto& rule : rules)
        for (int k = 0; k < static_cast<int>(m_zones.size()); ++k) {
            const auto& r = m_zones[k].zone.rules;
            if (k != i && std::find(r.begin(), r.end(), rule) != r.end()) { out.push_back({rule, k}); break; }
        }
    return out;
}

void ZoneEditor::Move(int i, int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    EditedZone& e = m_zones[i];
    e.zone.rect = e.zone.rect.Offset(dx, dy);
    e.moved.x += dx;
    e.moved.y += dy;
    e.rectChanged = true;
}

void ZoneEditor::SetRect(int i, const Box& r) {
    if (m_zones[i].zone.rect == r) return;
    m_zones[i].zone.rect = r;
    m_zones[i].rectChanged = true;
}

int ZoneEditor::Add(const Zone& z) {
    EditedZone e;
    e.zone = z;
    e.rectChanged = true;
    m_zones.push_back(e);
    return static_cast<int>(m_zones.size()) - 1;
}

void ZoneEditor::Remove(int i) { m_zones.erase(m_zones.begin() + i); }

void ZoneEditor::SetRules(int i, const std::vector<std::wstring>& rules) {
    for (int k = 0; k < static_cast<int>(m_zones.size()); ++k) {
        if (k == i) continue;
        auto& r = m_zones[k].zone.rules;
        r.erase(std::remove_if(r.begin(), r.end(), [&](const std::wstring& x) {
            return std::find(rules.begin(), rules.end(), x) != rules.end(); }), r.end());
    }
    m_zones[i].zone.rules = rules;
}

std::vector<Zone> ZoneEditor::Result(const std::vector<Zone>& saved) const {
    std::vector<Zone> out;
    for (const EditedZone& e : m_zones) {
        out.push_back(e.zone);
        if (!e.rectChanged && e.original >= 0) out.back().rect = saved[e.original].rect;
    }
    return out;
}
