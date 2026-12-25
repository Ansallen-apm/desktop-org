#include "helpers.h"

static ZoneEditor TwoZones() {
    return ZoneEditor({MakeZone({100, 100, 500, 400}, L".a,.b", L"A"), MakeZone({400, 100, 800, 300}, L".c", L"B")});
}

TEST(Editor, StartsUnchanged) {
    ZoneEditor e = TwoZones();
    ASSERT_EQ(e.Zones().size(), 2u);
    EXPECT_EQ(e.Zones()[1].original, 1);
    EXPECT_FALSE(e.Zones()[0].rectChanged);
    EXPECT_EQ(e.Zones()[0].moved, (Pt{}));
    EXPECT_TRUE(ZoneEditor({}).Zones().empty());
}

TEST(Editor, HitTest) {
    ZoneEditor e = TwoZones();
    int edges = -1;
    EXPECT_EQ(e.HitTest({50, 50}, 8, &edges), -1);
    EXPECT_EQ(edges, 0);
    EXPECT_EQ(e.HitTest({200, 200}, 8, &edges), 0); EXPECT_EQ(edges, 0);
    EXPECT_EQ(e.HitTest({104, 104}, 8, &edges), 0); EXPECT_EQ(edges, EdgeLeft | EdgeTop);
    EXPECT_EQ(e.HitTest({107, 200}, 8, &edges), 0); EXPECT_EQ(edges, EdgeLeft);
    EXPECT_EQ(e.HitTest({108, 200}, 8, &edges), 0); EXPECT_EQ(edges, 0);
    EXPECT_EQ(e.HitTest({200, 399}, 8, &edges), 0); EXPECT_EQ(edges, EdgeBottom);
    EXPECT_EQ(e.HitTest({200, 400}, 8, &edges), -1);  // bottom edge is outside
    EXPECT_EQ(e.HitTest({799, 299}, 8, &edges), 1); EXPECT_EQ(edges, EdgeRight | EdgeBottom);
    EXPECT_EQ(e.HitTest({792, 200}, 8, &edges), 1); EXPECT_EQ(edges, EdgeRight);
    EXPECT_EQ(e.HitTest({450, 200}, 8), 1);           // where zones overlap, the later (topmost) one wins
    EXPECT_EQ(e.HitTest({104, 104}, 0, &edges), 0); EXPECT_EQ(edges, 0);
}

TEST(Editor, DragCreateNormalizes) {
    EXPECT_EQ(ZoneEditor::DragCreate({300, 50}, {100, 200}), (Box{100, 50, 300, 200}));
    EXPECT_EQ(ZoneEditor::DragCreate({1, 2}, {1, 2}), (Box{1, 2, 1, 2}));
}

TEST(Editor, ResizeKeepsOppositeEdge) {
    Box o{100, 100, 300, 300};
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeLeft, -30, 99, 60), (Box{70, 100, 300, 300}));
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeLeft, 500, 0, 60), (Box{240, 100, 300, 300}));
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeTop, 0, 500, 60), (Box{100, 240, 300, 300}));
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeRight | EdgeBottom, -500, 20, 60), (Box{100, 100, 160, 320}));
    EXPECT_EQ(ZoneEditor::DragResize(o, EdgeLeft | EdgeTop, -10, -20, 60), (Box{90, 80, 300, 300}));
    EXPECT_EQ(ZoneEditor::DragResize(o, 0, 50, 50, 60), o);
}

TEST(Editor, MoveAccumulates) {
    ZoneEditor e = TwoZones();
    e.Move(0, 10, 20);
    e.Move(0, 5, -30);
    EXPECT_EQ(e.Zones()[0].zone.rect, (Box{115, 90, 515, 390}));
    EXPECT_EQ(e.Zones()[0].moved, (Pt{15, -10}));
    EXPECT_TRUE(e.Zones()[0].rectChanged);
    e.Move(1, 0, 0);
    EXPECT_FALSE(e.Zones()[1].rectChanged);
}

TEST(Editor, SnappedMove) {
    ZoneEditor e = TwoZones();
    EXPECT_EQ(e.SnappedMove(0, 37, -41), (Pt{37, -41}));  // no step: free movement
    e.Zones()[0].moveStep = {80, 100};
    EXPECT_EQ(e.SnappedMove(0, 39, 49), (Pt{0, 0}));
    EXPECT_EQ(e.SnappedMove(0, 40, 50), (Pt{80, 100}));
    EXPECT_EQ(e.SnappedMove(0, -39, -49), (Pt{0, 0}));
    EXPECT_EQ(e.SnappedMove(0, -40, -50), (Pt{-80, -100}));
    EXPECT_EQ(e.SnappedMove(0, 170, -260), (Pt{160, -300}));
    EXPECT_EQ(e.SnappedMove(1, 39, 49), (Pt{39, 49}));    // other zones are unaffected
}

TEST(Editor, SetRectMarksOnlyRealChanges) {
    ZoneEditor e = TwoZones();
    e.SetRect(0, {100, 100, 500, 400});
    EXPECT_FALSE(e.Zones()[0].rectChanged);
    e.SetRect(0, {100, 100, 600, 400});
    EXPECT_TRUE(e.Zones()[0].rectChanged);
    EXPECT_EQ(e.Zones()[0].moved, (Pt{}));  // resizing never moves icons
}

TEST(Editor, AddAndRemove) {
    ZoneEditor e = TwoZones();
    int i = e.Add(MakeZone({0, 0, 60, 60}, L".x", L"New"));
    EXPECT_EQ(i, 2);
    EXPECT_EQ(e.Zones()[2].original, -1);
    e.Remove(0);
    ASSERT_EQ(e.Zones().size(), 2u);
    EXPECT_EQ(e.Zones()[0].zone.name, L"B");
    EXPECT_EQ(e.Zones()[0].original, 1);
    EXPECT_EQ(e.HitTest({200, 200}, 8), -1);
}

TEST(Editor, Conflicts) {
    ZoneEditor e = TwoZones();
    auto c = e.Conflicts(1, {L".a", L".c", L".z", L".b"});
    ASSERT_EQ(c.size(), 2u);
    EXPECT_EQ(c[0].rule, L".a"); EXPECT_EQ(c[0].owner, 0);
    EXPECT_EQ(c[1].rule, L".b"); EXPECT_EQ(c[1].owner, 0);
    EXPECT_TRUE(e.Conflicts(0, {L".a", L".b"}).empty());  // a zone never conflicts with itself
    EXPECT_TRUE(e.Conflicts(0, {}).empty());
}

TEST(Editor, SetRulesTakesThemFromOthers) {
    ZoneEditor e = TwoZones();
    e.SetRules(1, {L".a", L".z"});
    EXPECT_EQ(e.Zones()[0].zone.rules, Strs{L".b"});
    EXPECT_EQ(e.Zones()[1].zone.rules, (Strs{L".a", L".z"}));
    e.SetRules(1, {});
    EXPECT_TRUE(e.Zones()[1].zone.rules.empty());
    EXPECT_EQ(e.Zones()[0].zone.rules, Strs{L".b"});
}

TEST(Editor, ResultKeepsSavedRectOfUntouchedZones) {
    // Zone 0 is saved off screen and shown pulled back; leaving it alone must not overwrite the saved place.
    std::vector<Zone> saved{MakeZone({5000, 0, 5100, 100}, L".a", L"far"), MakeZone({0, 0, 100, 100}, L".b"), MakeZone({200, 0, 300, 100}, L".c", L"gone")};
    auto shown = saved; shown[0].rect = {1800, 0, 1900, 100};
    ZoneEditor e(shown);
    e.Move(1, 10, 20);
    e.Zones()[0].zone.name = L"renamed";
    e.Remove(2);
    e.Add(MakeZone({7, 7, 77, 77}, L".n", L"new"));
    auto r = e.Result(saved);
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[0].rect, saved[0].rect);
    EXPECT_EQ(r[0].name, L"renamed");
    EXPECT_EQ(r[1].rect, (Box{10, 20, 110, 120}));
    EXPECT_EQ(r[2].rect, (Box{7, 7, 77, 77}));
    EXPECT_EQ(r[2].name, L"new");
}

TEST(Editor, MovedOffScreenZoneSavesItsNewPlace) {
    std::vector<Zone> saved{MakeZone({5000, 0, 5100, 100}, L"")};
    auto shown = saved; shown[0].rect = {1800, 0, 1900, 100};
    ZoneEditor e(shown);
    e.Move(0, -100, 0);
    EXPECT_EQ(e.Result(saved)[0].rect, (Box{1700, 0, 1800, 100}));
}
