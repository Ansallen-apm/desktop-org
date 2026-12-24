#include <gtest/gtest.h>
#include "config_format.h"
#include "sort_planner.h"
#include "zone_editor.h"
#include <random>

using Strs = std::vector<std::wstring>;

static Zone MakeZone(Box r, const std::wstring& rules, const std::wstring& name = L"Z") {
    Zone z; z.rect = r; z.rules = ParseRules(rules); z.name = name; return z;
}
static IconInfo Icon(const std::wstring& name, Pt pos, ItemKind kind = ItemKind::File) {
    return {L"C:\\Desktop\\" + name, name, kind, pos};
}
static std::vector<Box> Rects(const std::vector<Zone>& zs) {
    std::vector<Box> r; for (auto& z : zs) r.push_back(z.rect); return r;
}
static GridMetrics Grid() { GridMetrics g; g.cellW = 80; g.cellH = 100; g.iconOffset = {16, 2}; return g; }
static void Apply(std::vector<IconInfo>& icons, const SortPlan& p) { for (auto& m : p.moves) icons[m.index].pos = m.to; }

// ── rules ───────────────────────────────────────────────────────────────────
TEST(Rules, Extension) {
    EXPECT_EQ(GetExtension(L"document.pdf"), L".pdf");
    EXPECT_EQ(GetExtension(L"image.JPG"), L".jpg");
    EXPECT_EQ(GetExtension(L"archive.tar.gz"), L".gz");
    EXPECT_EQ(GetExtension(L"\x5831\x50F9.xlsx"), L".xlsx");
    EXPECT_EQ(GetExtension(L"no_extension"), L"");
    EXPECT_EQ(GetExtension(L"trailing."), L"");
}
TEST(Rules, ParseNormalizes) {
    EXPECT_EQ(ParseRules(L" .PDF, jpg;*.png\xFF0C.pdf  \x3001 .doc"), (Strs{L".pdf", L".jpg", L".png", L".doc"}));
    EXPECT_EQ(ParseRules(L"<folder>, <SHORTCUT>"), (Strs{kFolderRule, kShortcutRule}));
    EXPECT_TRUE(ParseRules(L" , ;").empty());
}
TEST(Rules, ParseReportsInvalid) {
    Strs bad;
    EXPECT_EQ(ParseRules(L".pdf, a/b, <x>, .", &bad), Strs{L".pdf"});
    EXPECT_EQ(bad, (Strs{L"a/b", L"<x>", L"."}));
}
TEST(Rules, TargetZone) {
    std::vector<Zone> z{MakeZone({}, L".doc"), MakeZone({}, L".docx"), MakeZone({}, L"<folder>, <shortcut>"), MakeZone({}, L".url")};
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.doc"), 0);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.DOCX"), 1);
    EXPECT_EQ(FindTargetZone(z, ItemKind::Folder, L"folder.doc"), 2);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"Chrome.lnk"), 2);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"site.url"), 3);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"README"), -1);
    EXPECT_EQ(FindTargetZone(z, ItemKind::System, L"x.doc"), -1);
}

// ── config ──────────────────────────────────────────────────────────────────
TEST(Config, RoundTrip) {
    std::wstring many;
    for (int i = 0; i < 100; ++i) many += L".ext" + std::to_wstring(i) + L",";
    std::vector<Zone> in{MakeZone({-1920, -100, -1500, 300}, many, L"\x5DE5\x4F5C=[1]"),
                         MakeZone({500, 10, 800, 50}, L"<folder>,<shortcut>", L"B")};
    in[0].color = 0xFFFFFF; in[1].color = 0x123456;
    std::vector<Zone> out;
    ASSERT_EQ(ParseConfig(SerializeConfig(in), out), ConfigStatus::Ok);
    ASSERT_EQ(out.size(), 2u);
    for (int i = 0; i < 2; ++i) {
        EXPECT_EQ(out[i].rect, in[i].rect);
        EXPECT_EQ(out[i].color, in[i].color);
        EXPECT_EQ(out[i].name, in[i].name);
        EXPECT_EQ(out[i].rules, in[i].rules);
    }
}
TEST(Config, ZeroZonesIsValid) {
    std::vector<Zone> out;
    EXPECT_EQ(ParseConfig(SerializeConfig({}), out), ConfigStatus::Ok);
    EXPECT_TRUE(out.empty());
}
TEST(Config, LegacyFile) {
    const wchar_t* old = L"[Zones]\r\nCount=2\r\n[Zone0]\r\nName=Work\r\nLeft=100\r\nTop=100\r\nRight=400\r\nBottom=300\r\nColor=255\r\nExtensions=.pdf, .doc\r\n"
                         L"[Zone1]\r\nName=B\r\nLeft=500\r\nTop=100\r\nRight=800\r\nBottom=300\r\nColor=1\r\nExtensions=.PDF, .jpg\r\n";
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(old, z), ConfigStatus::Legacy);
    EXPECT_EQ(z[0].rules, (Strs{L".pdf", L".doc"}));
    EXPECT_EQ(z[1].rules, Strs{L".jpg"});  // duplicate stays with the first zone
    EXPECT_FALSE(LostAllRules(z));
    ConvertLegacyCoordinates(z, {-1920, 0}, 144);
    EXPECT_EQ(z[0].rect, (Box{-1770, 150, -1320, 450}));
    for (auto& x : z) x.rules.clear();
    EXPECT_TRUE(LostAllRules(z));
}
TEST(Config, Garbage) {
    std::vector<Zone> z;
    EXPECT_EQ(ParseConfig(L"", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"hello\n[Zones]\nCount=abc", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=2\nCount=1\n[Zone0]\nLeft=9\nTop=0\nRight=1\nBottom=5", z), ConfigStatus::Invalid);
}

// ── planner ─────────────────────────────────────────────────────────────────
TEST(Natural, Order) {
    EXPECT_TRUE(NaturalLess(L"file2", L"File10"));
    EXPECT_FALSE(NaturalLess(L"file10", L"file2"));
    EXPECT_TRUE(NaturalLess(L"a", L"ab"));
    EXPECT_FALSE(NaturalLess(L"A", L"a"));
}
TEST(Planner, OrdersByTypeThenName) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 400}, L".pdf,.doc,<folder>,<shortcut>")};
    std::vector<IconInfo> icons{Icon(L"b10.pdf", {900, 0}), Icon(L"b2.pdf", {900, 100}), Icon(L"z.doc", {900, 200}),
                                Icon(L"app.lnk", {900, 300}), Icon(L"dir", {900, 400}, ItemKind::Folder)};
    SortPlan p = PlanSort(z, Rects(z), icons, Grid());
    EXPECT_EQ(p.placed, 5);
    Apply(icons, p);
    EXPECT_EQ(icons[4].pos, (Pt{16, 2}));
    EXPECT_EQ(icons[3].pos, (Pt{96, 2}));
    EXPECT_EQ(icons[2].pos, (Pt{16, 102}));
    EXPECT_EQ(icons[1].pos, (Pt{96, 102}));
    EXPECT_EQ(icons[0].pos, (Pt{16, 202}));
}
TEST(Planner, OverflowStaysPut) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100}), Icon(L"c.pdf", {900, 200}), Icon(L"d.pdf", {30, 5})};
    SortPlan p = PlanSort(z, Rects(z), icons, Grid());
    EXPECT_EQ(p.placed, 2);
    EXPECT_EQ(p.overflow[0], 2);
    Apply(icons, p);
    EXPECT_EQ(icons[0].pos, (Pt{16, 2}));
    EXPECT_EQ(icons[1].pos, (Pt{900, 100}));
    EXPECT_EQ(icons[2].pos, (Pt{900, 200}));
    EXPECT_EQ(icons[3].pos, (Pt{96, 2}));  // was already inside, keeps priority
}
TEST(Planner, AvoidsUnmatchedIcons) {
    std::vector<Zone> z{MakeZone({0, 0, 240, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"note.txt", {16, 2}), Icon(L"a.pdf", {900, 0})};
    SortPlan p = PlanSort(z, Rects(z), icons, Grid());
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].to, (Pt{96, 2}));
}
TEST(Planner, SnapsToDesktopGrid) {
    GridMetrics g = Grid(); g.snap = true; g.snapPhase = {5, 7};
    std::vector<Zone> z{MakeZone({-100, 10, 200, 300}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0})};
    SortPlan p = PlanSort(z, Rects(z), icons, g);
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].to, (Pt{-75 + 16, 107 + 2}));
}
TEST(Planner, RandomInvariants) {
    std::mt19937 rng(7);
    auto R = [&](int a, int b) { return a + int(rng() % unsigned(b - a + 1)); };
    const wchar_t* exts[] = {L".pdf", L".jpg", L".doc", L".txt", L".lnk"};
    for (int round = 0; round < 3000; ++round) {
        GridMetrics g = Grid();
        g.snap = R(0, 1) != 0; g.snapPhase = {R(0, 79), R(0, 99)};
        std::vector<Zone> z;
        const wchar_t* rules[] = {L".pdf,<folder>", L".jpg,<shortcut>", L".doc"};
        for (int i = 0; i < 3; ++i) { int l = R(-500, 900), t = R(-200, 600); z.push_back(MakeZone({l, t, l + R(60, 500), t + R(60, 450)}, rules[i])); }
        std::vector<IconInfo> icons;
        for (int i = 0, n = R(0, 40); i < n; ++i) {
            bool dir = R(0, 5) == 0;
            icons.push_back(Icon(L"n" + std::to_wstring(i) + (dir ? L"" : exts[R(0, 4)]), {R(-500, 1200), R(-200, 900)}, dir ? ItemKind::Folder : ItemKind::File));
        }
        SortPlan p = PlanSort(z, Rects(z), icons, g);
        auto after = icons; Apply(after, p);
        std::vector<char> moved(icons.size(), 0);
        for (auto& m : p.moves) {
            moved[m.index] = 1;
            int t = FindTargetZone(z, icons[m.index].kind, icons[m.index].name);
            ASSERT_GE(t, 0);
            ASSERT_TRUE(z[t].rect.Contains(IconCell(g, m.to)));
        }
        for (size_t a = 0; a < after.size(); ++a) for (size_t b = 0; b < after.size(); ++b)
            if (moved[a] && a != b) { ASSERT_FALSE(IconCell(g, after[a].pos).Intersects(OccupiedArea(g, after[b].pos))) << round; }
        SortPlan again = PlanSort(z, Rects(z), after, g);
        ASSERT_TRUE(again.moves.empty()) << "not idempotent, round " << round;
        ASSERT_EQ(again.overflow, p.overflow);
    }
}

// ── editor ──────────────────────────────────────────────────────────────────
TEST(Editor, HitTest) {
    ZoneEditor e({MakeZone({100, 100, 500, 400}, L""), MakeZone({400, 100, 800, 300}, L"")});
    int edges = 0;
    EXPECT_EQ(e.HitTest({50, 50}, 8), -1);
    EXPECT_EQ(e.HitTest({200, 200}, 8, &edges), 0); EXPECT_EQ(edges, 0);
    EXPECT_EQ(e.HitTest({104, 104}, 8, &edges), 0); EXPECT_EQ(edges, EdgeLeft | EdgeTop);
    EXPECT_EQ(e.HitTest({799, 299}, 8, &edges), 1); EXPECT_EQ(edges, EdgeRight | EdgeBottom);
    EXPECT_EQ(e.HitTest({450, 200}, 8), 1);  // topmost wins
}
TEST(Editor, ResizeKeepsOppositeEdge) {
    Box o{100, 100, 300, 300};
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeLeft, 500, 0, 60), (Box{240, 100, 300, 300}));
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeRight | EdgeBottom, -500, 20, 60), (Box{100, 100, 160, 320}));
}
TEST(Editor, ResultKeepsUntouchedSavedRect) {
    std::vector<Zone> saved{MakeZone({5000, 0, 5100, 100}, L".a"), MakeZone({0, 0, 100, 100}, L".b")};
    auto shown = saved; shown[0].rect = {1800, 0, 1900, 100};
    ZoneEditor e(shown);
    e.Move(1, 10, 20); e.Move(1, 5, 0);
    e.SetRules(1, {L".a", L".c"});
    auto r = e.Result(saved);
    EXPECT_EQ(r[0].rect, saved[0].rect);
    EXPECT_TRUE(r[0].rules.empty());
    EXPECT_EQ(r[1].rect, (Box{15, 20, 115, 120}));
    EXPECT_EQ(e.Zones()[1].moved, (Pt{15, 20}));
}
