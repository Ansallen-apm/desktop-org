#pragma once
#include <gtest/gtest.h>
#include "app_logic.h"
#include "config_format.h"
#include "ui_text.h"
#include <set>

using Strs = std::vector<std::wstring>;

inline Zone MakeZone(Box r, const std::wstring& rules, const std::wstring& name = L"Z") {
    Zone z; z.rect = r; z.rules = ParseRules(rules); z.name = name; return z;
}
inline IconInfo Icon(const std::wstring& name, Pt pos, ItemKind kind = ItemKind::File) {
    return {L"C:\\Desktop\\" + name, name, kind, pos};
}
// Whole zone usable, grid starting at 0,0.
inline std::vector<ZoneArea> Areas(const std::vector<Zone>& zs) {
    std::vector<ZoneArea> r; for (auto& z : zs) r.push_back({z.rect, {}}); return r;
}
inline GridMetrics Grid() { GridMetrics g; g.cellW = 80; g.cellH = 100; g.iconOffset = {16, 2}; return g; }
inline void Apply(std::vector<IconInfo>& icons, const SortPlan& p) { for (auto& m : p.moves) icons[m.index].pos = m.to; }

// A desktop that can misbehave the way Explorer does.
class FakeDesktop : public IconDesktop {
public:
    DesktopSnapshot state;
    int  reads = 0, positions = 0;
    int  failReadAt = 0;            // number of the Read call that fails, 0 = never
    bool failPosition = false;
    bool autoArrangeLocked = false; // SetAutoArrange fails
    bool autoArrangeSticky = false; // SetAutoArrange reports success but nothing changes
    std::map<std::wstring, int> bump;       // name -> how many times it lands one cell too far right
    std::set<std::wstring> vanishOnPosition; // names deleted while positioning

    FakeDesktop() { state.grid = Grid(); }
    void Add(const std::wstring& name, Pt pos, ItemKind kind = ItemKind::File) { state.icons.push_back(Icon(name, pos, kind)); }
    Pt At(const std::wstring& name) const {
        for (auto& i : state.icons) if (i.name == name) return i.pos;
        return {-99999, -99999};
    }
    IconPositions Positions() const { IconPositions p; for (auto& i : state.icons) p[i.id] = i.pos; return p; }

    bool Read(DesktopSnapshot& out) override {
        if (++reads == failReadAt) return false;
        out = m_last = state;
        return true;
    }
    bool SetAutoArrange(bool on) override {
        if (autoArrangeLocked) return false;
        if (!autoArrangeSticky) state.autoArrange = on;
        return true;
    }
    int  locates = 0;
    bool failLocate = false;
    bool Locate(const std::vector<int>& indices, std::vector<Pt>& at, std::vector<char>& found) override {
        ++locates;
        if (failLocate) return false;
        at.assign(indices.size(), Pt{});
        found.assign(indices.size(), 0);
        for (size_t k = 0; k < indices.size(); ++k) {
            if (indices[k] < 0 || indices[k] >= int(m_last.icons.size())) return false;
            for (auto& i : state.icons)
                if (i.id == m_last.icons[indices[k]].id) { at[k] = i.pos; found[k] = 1; }
        }
        return true;
    }
    bool Position(const std::vector<IconMove>& moves) override {
        ++positions;
        if (failPosition) return false;
        for (const IconMove& m : moves) {
            if (m.index < 0 || m.index >= int(m_last.icons.size())) return false;
            const std::wstring id = m_last.icons[m.index].id;
            for (auto& i : state.icons) {
                if (i.id != id) continue;
                i.pos = m.to;
                auto b = bump.find(i.name);
                if (b != bump.end() && b->second > 0) { --b->second; i.pos.x += state.grid.cellW; }
            }
        }
        for (auto it = state.icons.begin(); it != state.icons.end();)
            it = vanishOnPosition.count(it->name) ? state.icons.erase(it) : it + 1;
        return true;
    }

private:
    DesktopSnapshot m_last;
};

inline ScreenInfo PlainScreen(Box workArea = {0, 0, 1920, 1080}) {
    ScreenInfo s;
    s.contentRect = [](const Box& z) { return z; };
    s.workArea = [workArea](const Box&) { return workArea; };
    return s;
}

struct EnglishText : ::testing::Test {
    void SetUp() override { SetChinese(false); }
    void TearDown() override { SetChinese(false); }
};
