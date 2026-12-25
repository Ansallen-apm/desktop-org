#include "helpers.h"
#include <random>

TEST(Natural, Order) {
    EXPECT_TRUE(NaturalLess(L"file2", L"File10"));
    EXPECT_FALSE(NaturalLess(L"file10", L"file2"));
    EXPECT_TRUE(NaturalLess(L"a", L"ab"));
    EXPECT_FALSE(NaturalLess(L"ab", L"a"));
    EXPECT_FALSE(NaturalLess(L"A", L"a"));       // case-insensitive: equal
    EXPECT_FALSE(NaturalLess(L"a", L"A"));
    EXPECT_FALSE(NaturalLess(L"x007", L"x7"));   // leading zeros are ignored: equal
    EXPECT_FALSE(NaturalLess(L"x7", L"x007"));
    EXPECT_TRUE(NaturalLess(L"a9b", L"a10a"));
    EXPECT_TRUE(NaturalLess(L"1", L"a"));
    EXPECT_TRUE(NaturalLess(L"", L"a"));
    EXPECT_FALSE(NaturalLess(L"", L""));
    EXPECT_TRUE(NaturalLess(L"v99999999999999999998", L"v99999999999999999999"));  // longer than any integer type
}

TEST(Geometry, CellAndOccupiedArea) {
    GridMetrics g = Grid();
    EXPECT_EQ(IconCell(g, {16, 2}), (Box{0, 0, 80, 100}));
    EXPECT_EQ(IconCell(g, {-64, -98}), (Box{-80, -100, 0, 0}));
    EXPECT_EQ(OccupiedArea(g, {16, 2}), (Box{8, 10, 72, 90}));
    EXPECT_TRUE(IconInBox(g, {16, 2}, {0, 0, 41, 51}));    // cell centre 40,50 is inside
    EXPECT_FALSE(IconInBox(g, {16, 2}, {0, 0, 40, 51}));
}

TEST(Planner, OrdersByTypeThenName) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 400}, L".pdf,.doc,<folder>,<shortcut>")};
    std::vector<IconInfo> icons{Icon(L"b10.pdf", {900, 0}), Icon(L"b2.pdf", {900, 100}), Icon(L"z.doc", {900, 200}),
                                Icon(L"app.lnk", {900, 300}), Icon(L"dir", {900, 400}, ItemKind::Folder), Icon(L"web.URL", {900, 500})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    EXPECT_EQ(p.placed, 6);
    EXPECT_EQ(p.overflow, std::vector<int>{0});
    Apply(icons, p);
    EXPECT_EQ(icons[4].pos, (Pt{16, 2}));     // folder
    EXPECT_EQ(icons[3].pos, (Pt{96, 2}));     // shortcuts, by name
    EXPECT_EQ(icons[5].pos, (Pt{16, 102}));
    EXPECT_EQ(icons[2].pos, (Pt{96, 102}));   // .doc before .pdf
    EXPECT_EQ(icons[1].pos, (Pt{16, 202}));   // b2 before b10
    EXPECT_EQ(icons[0].pos, (Pt{96, 202}));
}

TEST(Planner, FolderNamedLikeAFileIsAFolder) {
    std::vector<Zone> z{MakeZone({0, 0, 80, 100}, L".pdf"), MakeZone({200, 0, 280, 100}, L"<folder>")};
    std::vector<IconInfo> icons{Icon(L"scans.pdf", {900, 0}, ItemKind::Folder)};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].to, (Pt{216, 2}));
}

TEST(Planner, UsesTheGivenNameOrder) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid(), [](const std::wstring& a, const std::wstring& b) { return a > b; });
    Apply(icons, p);
    EXPECT_EQ(icons[1].pos, (Pt{16, 2}));
    EXPECT_EQ(icons[0].pos, (Pt{96, 2}));
}

TEST(Planner, SameNameIsOrderedByPath) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".lnk")};
    std::vector<IconInfo> a{{L"C:\\Users\\Public\\Desktop\\App.lnk", L"App.lnk", ItemKind::File, {900, 0}},
                            {L"C:\\Users\\Me\\Desktop\\App.lnk", L"App.lnk", ItemKind::File, {900, 100}}};
    std::vector<IconInfo> b{a[1], a[0]};
    SortPlan pa = PlanSort(z, Areas(z), a, Grid()), pb = PlanSort(z, Areas(z), b, Grid());
    Apply(a, pa); Apply(b, pb);
    EXPECT_EQ(a[1].pos, (Pt{16, 2}));
    EXPECT_EQ(b[0].pos, (Pt{16, 2}));  // same result whatever order Explorer lists them in
}

TEST(Planner, OverflowStaysPut) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100}), Icon(L"c.pdf", {900, 200}), Icon(L"d.pdf", {30, 5})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    EXPECT_EQ(p.placed, 2);
    EXPECT_EQ(p.overflow[0], 2);
    Apply(icons, p);
    EXPECT_EQ(icons[0].pos, (Pt{16, 2}));
    EXPECT_EQ(icons[1].pos, (Pt{900, 100}));
    EXPECT_EQ(icons[2].pos, (Pt{900, 200}));
    EXPECT_EQ(icons[3].pos, (Pt{96, 2}));  // was already inside, so it keeps its place in the zone
}

TEST(Planner, ZoneSmallerThanACell) {
    std::vector<Zone> z{MakeZone({0, 0, 79, 99}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    EXPECT_TRUE(p.moves.empty());
    EXPECT_EQ(p.placed, 0);
    EXPECT_EQ(p.overflow[0], 1);
}

TEST(Planner, AvoidsIconsThatDoNotBelong) {
    std::vector<Zone> z{MakeZone({0, 0, 240, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"note.txt", {16, 2}), Icon(L"Recycle Bin", {176, 2}, ItemKind::System), Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].index, 2);
    EXPECT_EQ(p.moves[0].to, (Pt{96, 2}));
    EXPECT_EQ(p.overflow[0], 1);
}

TEST(Planner, SystemIconsNeverMove) {
    std::vector<Zone> z{MakeZone({0, 0, 240, 100}, L".pdf,<folder>,<shortcut>")};
    std::vector<IconInfo> icons{Icon(L"x.pdf", {900, 0}, ItemKind::System), Icon(L"y.lnk", {900, 100}, ItemKind::System)};
    EXPECT_TRUE(PlanSort(z, Areas(z), icons, Grid()).moves.empty());
}

TEST(Planner, OverflowingIconBlocksItsCell) {
    // b.jpg does not fit in its own zone and stays where it is - inside the pdf zone, costing that zone a cell.
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf"), MakeZone({500, 0, 579, 100}, L".jpg")};
    std::vector<IconInfo> icons{Icon(L"b.jpg", {16, 2}), Icon(L"a.pdf", {900, 0}), Icon(L"c.pdf", {900, 100})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    EXPECT_EQ(p.overflow, (std::vector<int>{1, 1}));
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].to, (Pt{96, 2}));
}

TEST(Planner, OverlappingZonesDoNotShareACell) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf"), MakeZone({80, 0, 240, 100}, L".jpg")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100}), Icon(L"c.jpg", {900, 200}), Icon(L"d.jpg", {900, 300})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    Apply(icons, p);
    EXPECT_EQ(p.placed, 3);
    EXPECT_EQ(p.overflow, (std::vector<int>{0, 1}));
    for (size_t a = 0; a < 3; ++a) for (size_t b = a + 1; b < 3; ++b) EXPECT_NE(icons[a].pos, icons[b].pos);
}

TEST(Planner, AlreadySortedMeansNoMoves) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {16, 2}), Icon(L"b.pdf", {96, 2})};
    SortPlan p = PlanSort(z, Areas(z), icons, Grid());
    EXPECT_TRUE(p.moves.empty());
    EXPECT_EQ(p.placed, 2);  // still counted as sorted
}

TEST(Planner, TitleAreaIsLeftFree) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 200}, L".pdf")};
    std::vector<ZoneArea> areas{{Box{4, 32, 156, 196}, {}}};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.pdf", {900, 100})};
    SortPlan p = PlanSort(z, areas, icons, Grid());
    ASSERT_EQ(p.moves.size(), 1u);  // 152 px wide: one column only
    EXPECT_EQ(p.moves[0].to, (Pt{4 + 16, 32 + 2}));
    EXPECT_EQ(p.overflow[0], 1);
}

TEST(Planner, SnapsToTheDesktopGrid) {
    GridMetrics g = Grid(); g.snap = true;
    std::vector<Zone> z{MakeZone({-100, 10, 200, 300}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0})};
    SortPlan p = PlanSort(z, {{z[0].rect, {5, 7}}}, icons, g);
    ASSERT_EQ(p.moves.size(), 1u);
    EXPECT_EQ(p.moves[0].to, (Pt{-75 + 16, 107 + 2}));  // first cell at x = 5 (mod 80), y = 7 (mod 100)
}

TEST(Planner, EachZoneHasItsOwnGridPhase) {
    GridMetrics g = Grid(); g.snap = true;
    std::vector<Zone> z{MakeZone({0, 0, 200, 200}, L".pdf"), MakeZone({2000, 0, 2200, 200}, L".jpg")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0}), Icon(L"b.jpg", {900, 100})};
    SortPlan p = PlanSort(z, {{z[0].rect, {0, 0}}, {z[1].rect, {30, 40}}}, icons, g);
    Apply(icons, p);
    EXPECT_EQ(icons[0].pos, (Pt{16, 2}));
    EXPECT_EQ(icons[1].pos, (Pt{2030 + 16, 40 + 2}));
}

TEST(Planner, BadInputGivesAnEmptyPlan) {
    std::vector<Zone> z{MakeZone({0, 0, 160, 100}, L".pdf")};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {900, 0})};
    GridMetrics zero = Grid(); zero.cellW = 0;
    EXPECT_TRUE(PlanSort(z, Areas(z), icons, zero).moves.empty());
    EXPECT_TRUE(PlanSort(z, {}, icons, Grid()).moves.empty());  // areas do not match zones
    EXPECT_TRUE(PlanSort({}, {}, icons, Grid()).moves.empty());
    SortPlan none = PlanSort(z, Areas(z), {}, Grid());
    EXPECT_EQ(none.placed, 0);
    EXPECT_EQ(none.overflow, std::vector<int>{0});
}

// Whatever the layout: nothing overlaps, nothing leaves its zone, every icon is accounted for,
// and sorting again changes nothing.
TEST(Planner, RandomInvariants) {
    std::mt19937 rng(7);
    auto R = [&](int a, int b) { return a + int(rng() % unsigned(b - a + 1)); };
    const wchar_t* exts[] = {L".pdf", L".jpg", L".doc", L".txt", L".lnk"};
    const wchar_t* rules[] = {L".pdf,<folder>", L".jpg,<shortcut>", L".doc"};
    for (int round = 0; round < 3000; ++round) {
        GridMetrics g = Grid();
        g.snap = R(0, 1) != 0;
        std::vector<Zone> z;
        std::vector<ZoneArea> areas;
        for (int i = 0; i < 3; ++i) {
            int l = R(-500, 900), t = R(-200, 600);
            z.push_back(MakeZone({l, t, l + R(60, 500), t + R(60, 450)}, rules[i]));
            Box content = z[i].rect; content.top += R(0, 40);
            areas.push_back({content, {R(0, 79), R(0, 99)}});
        }
        std::vector<IconInfo> icons;
        int belong = 0;
        for (int i = 0, n = R(0, 40); i < n; ++i) {
            bool dir = R(0, 5) == 0;
            icons.push_back(Icon(L"n" + std::to_wstring(i) + (dir ? L"" : exts[R(0, 4)]), {R(-500, 1200), R(-200, 900)}, dir ? ItemKind::Folder : ItemKind::File));
            belong += FindTargetZone(z, icons.back().kind, icons.back().name) >= 0;
        }
        SortPlan p = PlanSort(z, areas, icons, g);
        ASSERT_EQ(p.placed + p.overflow[0] + p.overflow[1] + p.overflow[2], belong) << round;
        auto after = icons; Apply(after, p);
        std::vector<char> moved(icons.size(), 0);
        for (auto& m : p.moves) {
            ASSERT_FALSE(moved[m.index]) << "moved twice, round " << round;
            moved[m.index] = 1;
            int t = FindTargetZone(z, icons[m.index].kind, icons[m.index].name);
            ASSERT_GE(t, 0) << round;
            ASSERT_TRUE(areas[t].content.Contains(IconCell(g, m.to))) << round;
            ASSERT_NE(icons[m.index].pos, m.to) << round;
        }
        for (size_t a = 0; a < after.size(); ++a) for (size_t b = 0; b < after.size(); ++b)
            if (moved[a] && a != b) { ASSERT_FALSE(IconCell(g, after[a].pos).Intersects(OccupiedArea(g, after[b].pos))) << round; }
        SortPlan again = PlanSort(z, areas, after, g);
        ASSERT_TRUE(again.moves.empty()) << "not idempotent, round " << round;
        ASSERT_EQ(again.overflow, p.overflow) << round;
        ASSERT_EQ(again.placed, p.placed) << round;
    }
}

TEST(Planner, AnIconOnTheTitleDoesNotEmptyAFullZone) {
    GridMetrics g = Grid();
    g.snap = true;
    // room for two cells; a sits on the title strip above them, b and c hold the cells
    std::vector<Zone> zones{MakeZone({0, 0, 160, 250}, L".pdf", L"Docs")};
    std::vector<ZoneArea> areas{{Box{0, 50, 160, 250}, Pt{0, 0}}};
    std::vector<IconInfo> icons{Icon(L"a.pdf", {16, 2}), Icon(L"b.pdf", {16, 102}), Icon(L"c.pdf", {96, 102})};
    SortPlan p = PlanSort(zones, areas, icons, g);
    EXPECT_EQ(p.placed, 2);
    EXPECT_EQ(p.overflow[0], 1);
    EXPECT_TRUE(p.moves.empty());  // b and c stay where they are, a is the one left out
}
