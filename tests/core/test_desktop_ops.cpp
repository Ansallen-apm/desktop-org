#include "helpers.h"

static std::vector<Zone> PdfZone() { return {MakeZone({400, 0, 560, 200}, L".pdf", L"Docs")}; }

TEST(FitSpacing, PrefersTheFirstCandidateWithoutEvidence) {
    EXPECT_EQ(FitSpacing({113, 75}, {}), 113);
    EXPECT_EQ(FitSpacing({113, 75}, {40}), 113);
    EXPECT_EQ(FitSpacing({113, 75}, {40, 40, 40}), 113);  // one column says nothing
    EXPECT_EQ(FitSpacing({0, -5, 75}, {1, 2}), 75);
    EXPECT_EQ(FitSpacing({}, {1, 2}), 0);
}
TEST(FitSpacing, IconPositionsSettleIt) {
    // Explorer lays icons out 113 apart while reporting 75 (150% scaling on Windows 11).
    EXPECT_EQ(FitSpacing({75, 113}, {20, 133, 246, 359}), 113);
    EXPECT_EQ(FitSpacing({113, 75}, {20, 133, 246, 359}), 113);
    // ...and the other way round, with coordinates left of the primary monitor.
    EXPECT_EQ(FitSpacing({113, 75}, {-130, -55, 20, 170}), 75);
}
TEST(FitSpacing, IgnoresTheStepBetweenMonitors) {
    // Rows 100 apart on two monitors whose grids are 37 out of step; most icons are on the second one.
    EXPECT_EQ(FitSpacing({103, 102, 104, 101, 105, 100, 106, 155}, {2, 102, -1041, -941, -841, -741, -641, -541}), 100);
    // The same value listed many times counts once.
    EXPECT_EQ(FitSpacing({90, 80}, {16, 16, 16, 96, 96, 176}), 80);
}

// Two monitors side by side, 1920 wide: with 80-pixel cells their grids are out of step.
static ScreenInfo TwoScreens() {
    ScreenInfo s = PlainScreen();
    s.workArea = [](const Box& z) { return z.left + z.Width() / 2 < 0 ? Box{-1920, 0, 0, 1040} : Box{0, 0, 1920, 1040}; };
    return s;
}
TEST(AlignMovedZones, AZoneMovedToAnotherMonitorLandsOnItsGrid) {
    DesktopSnapshot d;
    d.grid = Grid();
    d.grid.snap = true;
    // left monitor: cells start at -1920, which is 0 modulo 80 only by luck; use 1000-wide offsets to break it
    const int leftCell = -1920 + 30;                     // that monitor's grid starts 30 further
    d.icons = {Icon(L"a.pdf", {leftCell + 80 + 16, 100 + 2}), Icon(L"b.pdf", {leftCell + 160 + 16, 100 + 2}),
               Icon(L"on primary.txt", {16, 2}), Icon(L"too.txt", {96, 2})};
    std::vector<Zone> shown{MakeZone({leftCell + 70, 60, leftCell + 470, 400}, {L".pdf"})};
    ZoneEditor editor(shown);
    editor.Zones()[0].moveStep = {80, 100};
    editor.Move(0, 2000, 200);                           // dragged onto the primary monitor
    const Pt dragged = editor.Zones()[0].moved;
    EXPECT_EQ(dragged, (Pt{2000, 200}));                 // whole cells
    AlignMovedZones(d, shown, TwoScreens(), editor);
    const Pt moved = editor.Zones()[0].moved;
    EXPECT_LE(std::abs(moved.x - dragged.x), 40);
    EXPECT_EQ(moved.y, 200);                             // rows are in step
    // the icons land exactly on the primary grid, and the zone moved by the same distance
    EXPECT_EQ((leftCell + 80 + moved.x) % 80, 0);
    EXPECT_EQ(editor.Zones()[0].zone.rect, shown[0].rect.Offset(moved.x, moved.y));
}
TEST(AlignMovedZones, LeavesOtherMovesAlone) {
    DesktopSnapshot d;
    d.grid = Grid();
    d.grid.snap = true;
    d.icons = {Icon(L"a.pdf", {96, 102}), Icon(L"b.txt", {16, 2})};
    std::vector<Zone> shown{MakeZone({70, 60, 470, 400}, {L".pdf"}), MakeZone({900, 60, 1200, 400}, {L".zip"})};
    ZoneEditor editor(shown);
    editor.Zones()[0].moveStep = {80, 100};
    editor.Move(0, 160, 100);                            // same monitor, whole cells
    editor.Move(1, 33, 7);                               // holds no icons: moves freely
    AlignMovedZones(d, shown, TwoScreens(), editor);
    EXPECT_EQ(editor.Zones()[0].moved, (Pt{160, 100}));
    EXPECT_EQ(editor.Zones()[1].moved, (Pt{33, 7}));
    d.grid.snap = false;                                 // nothing to align to
    ZoneEditor free(shown);
    free.Move(0, 2000, 3);
    AlignMovedZones(d, shown, TwoScreens(), free);
    EXPECT_EQ(free.Zones()[0].moved, (Pt{2000, 3}));
}

TEST(FitSpacing, CorrectsARoundingError) {
    // 107 at 150% is 160.5: the real grid is 160.
    EXPECT_EQ(FitSpacing({161, 160, 162, 159, 163, 107}, {2, 162, 322, 482, 802}), 160);
}

TEST(SnapPhase, TakenFromIconsInTheWorkArea) {
    DesktopSnapshot d; d.grid = Grid();
    d.icons = {Icon(L"a", {5 + 16, 7 + 2}), Icon(L"b", {85 + 16, 207 + 2}), Icon(L"odd", {33 + 16, 7 + 2}),
               Icon(L"other monitor", {2000 + 16, 50 + 2})};
    EXPECT_EQ(SnapPhase(d, {0, 0, 1920, 1080}), (Pt{5, 7}));
    EXPECT_EQ(SnapPhase(d, {1920, 0, 3840, 1080}), (Pt{0, 50}));   // 2000 mod 80 = 0
}

TEST(SnapPhase, FallsBackToTheWorkAreaCorner) {
    DesktopSnapshot d; d.grid = Grid();
    EXPECT_EQ(SnapPhase(d, {0, 0, 1920, 1080}), (Pt{0, 0}));
    EXPECT_EQ(SnapPhase(d, {70, 40, 1920, 1080}), (Pt{70, 40}));       // taskbar on the left or top
    EXPECT_EQ(SnapPhase(d, {-1930, -150, 0, 900}), (Pt{70, 50}));      // negative coordinates
    d.grid.cellW = 0;
    EXPECT_EQ(SnapPhase(d, {70, 40, 1920, 1080}), (Pt{}));
}

TEST(ZoneOfIcon, TopmostZoneWins) {
    GridMetrics g = Grid();
    std::vector<Zone> z{MakeZone({0, 0, 200, 200}, L""), MakeZone({100, 0, 300, 200}, L"")};
    EXPECT_EQ(ZoneOfIcon(g, {16, 2}, z), 0);
    EXPECT_EQ(ZoneOfIcon(g, {110, 2}, z), 1);   // centre 150,50 is in both
    EXPECT_EQ(ZoneOfIcon(g, {900, 2}, z), -1);
}

TEST(MoveSteps, OnlyForZonesWithIconsWhenSnapIsOn) {
    DesktopSnapshot d; d.grid = Grid();
    d.icons = {Icon(L"a", {416, 2})};
    std::vector<Zone> z{MakeZone({400, 0, 560, 200}, L""), MakeZone({0, 0, 100, 100}, L"")};
    EXPECT_EQ(MoveSteps(d, z), (std::vector<Pt>{{}, {}}));
    d.grid.snap = true;
    EXPECT_EQ(MoveSteps(d, z), (std::vector<Pt>{{80, 100}, {}}));
}

TEST(Sort, MovesIconsAndReportsWhatItDid) {
    FakeDesktop desk;
    desk.Add(L"b.pdf", {16, 2});
    desk.Add(L"a.pdf", {16, 102});
    desk.Add(L"note.txt", {16, 202});
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{416, 2}));
    EXPECT_EQ(desk.At(L"b.pdf"), (Pt{496, 2}));
    EXPECT_EQ(desk.At(L"note.txt"), (Pt{16, 202}));
    EXPECT_EQ(r.placed, 2);
    EXPECT_EQ(r.overflow, std::vector<int>{0});
    ASSERT_EQ(r.before.size(), 2u);
    EXPECT_EQ(r.before[L"C:\\Desktop\\a.pdf"], (Pt{16, 102}));
    EXPECT_EQ(desk.positions, 1);  // one batch
}

TEST(Sort, SecondRunTouchesNothing) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    SortReport r;
    SortDesktop(desk, PdfZone(), PlainScreen(), false, r);
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.positions, 1);
    EXPECT_TRUE(r.before.empty());
    EXPECT_EQ(r.placed, 1);
}

TEST(Sort, UsesContentRectAndTheMonitorGrid) {
    FakeDesktop desk;
    desk.state.grid.snap = true;
    desk.Add(L"a.pdf", {16, 2});
    ScreenInfo s = PlainScreen({30, 40, 1920, 1080});          // no icon in it shows the grid: corner is used
    s.contentRect = [](const Box& z) { return Box{z.left, z.top + 32, z.right, z.bottom}; };
    std::vector<Zone> z{MakeZone({400, 0, 700, 400}, L".pdf")};
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, z, s, false, r), ActionResult::Ok);
    // a.pdf itself sits at phase 0,0 inside the work area, so the grid is taken from it
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{400 + 16, 100 + 2}));
}

TEST(Sort, UsesTheGivenNameOrder) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.Add(L"b.pdf", {16, 102});
    ScreenInfo s = PlainScreen();
    s.nameLess = [](const std::wstring& a, const std::wstring& b) { return a > b; };
    SortReport r;
    SortDesktop(desk, PdfZone(), s, false, r);
    EXPECT_EQ(desk.At(L"b.pdf"), (Pt{416, 2}));
}

TEST(Sort, AutoArrangeAsksFirst) {
    FakeDesktop desk;
    desk.state.autoArrange = true;
    desk.Add(L"a.pdf", {16, 2});
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::AutoArrange);
    EXPECT_EQ(desk.positions, 0);
    EXPECT_TRUE(desk.state.autoArrange);
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{16, 2}));

    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), true, r), ActionResult::Ok);
    EXPECT_FALSE(desk.state.autoArrange);
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{416, 2}));
}

TEST(Sort, AutoArrangeThatCannotBeTurnedOff) {
    for (int mode = 0; mode < 2; ++mode) {
        FakeDesktop desk;
        desk.state.autoArrange = true;
        (mode ? desk.autoArrangeSticky : desk.autoArrangeLocked) = true;
        desk.Add(L"a.pdf", {16, 2});
        SortReport r;
        EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), true, r), ActionResult::Failed) << mode;
        EXPECT_EQ(desk.positions, 0) << mode;
    }
}

TEST(Sort, DesktopNotReadable) {
    FakeDesktop desk;
    desk.failReadAt = 1;
    desk.Add(L"a.pdf", {16, 2});
    SortReport r;
    r.placed = 9;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Failed);
    EXPECT_EQ(r.placed, 0);  // report is reset
    EXPECT_EQ(desk.positions, 0);
}

TEST(Sort, FailureWhilePositioningStillAllowsUndo) {
    FakeDesktop desk;
    desk.failPosition = true;
    desk.Add(L"a.pdf", {16, 2});
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Failed);
    EXPECT_EQ(r.before.size(), 1u);

    FakeDesktop desk2;
    desk2.failReadAt = 2;  // the check after positioning fails
    desk2.Add(L"a.pdf", {16, 2});
    EXPECT_EQ(SortDesktop(desk2, PdfZone(), PlainScreen(), false, r), ActionResult::Failed);
    EXPECT_EQ(r.before.size(), 1u);
}

TEST(Sort, RetriesAnIconExplorerPutElsewhere) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.Add(L"b.pdf", {16, 102});
    desk.bump[L"a.pdf"] = 1;
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.positions, 2);
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{416, 2}));
    EXPECT_EQ(desk.At(L"b.pdf"), (Pt{496, 2}));
}

TEST(Sort, ReportsIconsThatWillNotStay) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.bump[L"a.pdf"] = 5;
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Misplaced);
    EXPECT_EQ(desk.positions, 2);  // no endless retrying
}

TEST(Sort, SmallOffsetsFromExplorerAreAccepted) {
    class Nudging : public FakeDesktop {
        bool Position(const std::vector<IconMove>& m) override {
            bool ok = FakeDesktop::Position(m);
            for (auto& i : state.icons) if (i.name == L"a.pdf") { i.pos.x += 39; i.pos.y -= 49; }  // under half a cell
            return ok;
        }
    } desk;
    desk.Add(L"a.pdf", {16, 2});
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.positions, 1);
}

TEST(Sort, FileDeletedMeanwhile) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.Add(L"b.pdf", {16, 102});
    desk.vanishOnPosition.insert(L"a.pdf");
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"b.pdf"), (Pt{496, 2}));
}

TEST(Sort, StragglerDeletedBeforeTheRetry) {
    struct Desk : FakeDesktop {
        bool Read(DesktopSnapshot& o) override {
            bool ok = FakeDesktop::Read(o);
            if (reads == 2) state.icons.clear();  // gone right after the check saw it in the wrong place
            return ok;
        }
    } desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.bump[L"a.pdf"] = 5;
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.positions, 2);
}

TEST(Sort, NoZonesOrNoIcons) {
    FakeDesktop desk;
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    desk.Add(L"a.pdf", {16, 2});
    EXPECT_EQ(SortDesktop(desk, {}, PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.positions, 0);
    EXPECT_EQ(r.placed, 0);
}

TEST(Undo, RestoresExactlyWhatSortMoved) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {16, 2});
    desk.Add(L"b.pdf", {16, 102});
    desk.Add(L"note.txt", {16, 202});
    const IconPositions start = desk.Positions();
    SortReport r;
    SortDesktop(desk, PdfZone(), PlainScreen(), false, r);
    ASSERT_NE(desk.Positions(), start);

    desk.Add(L"new.pdf", {700, 700});               // appeared after sorting
    desk.state.icons.erase(desk.state.icons.begin()); // a.pdf deleted after sorting
    int n = 0;
    EXPECT_EQ(RestoreIcons(desk, r.before, n), ActionResult::Ok);
    EXPECT_EQ(n, 1);
    EXPECT_EQ(desk.At(L"b.pdf"), (Pt{16, 102}));
    EXPECT_EQ(desk.At(L"note.txt"), (Pt{16, 202}));
    EXPECT_EQ(desk.At(L"new.pdf"), (Pt{700, 700}));
}

TEST(Undo, Failures) {
    FakeDesktop desk;
    desk.Add(L"a.pdf", {416, 2});
    IconPositions before{{L"C:\\Desktop\\a.pdf", {16, 2}}};
    int n = 7;
    desk.failReadAt = 1;
    EXPECT_EQ(RestoreIcons(desk, before, n), ActionResult::Failed);
    EXPECT_EQ(n, 0);
    desk.state.autoArrange = true;
    EXPECT_EQ(RestoreIcons(desk, before, n), ActionResult::AutoArrange);
    EXPECT_EQ(desk.At(L"a.pdf"), (Pt{416, 2}));
    desk.state.autoArrange = false;
    desk.failPosition = true;
    EXPECT_EQ(RestoreIcons(desk, before, n), ActionResult::Failed);
    EXPECT_EQ(n, 1);
    desk.failPosition = false;
    EXPECT_EQ(RestoreIcons(desk, {}, n), ActionResult::Ok);
    EXPECT_EQ(n, 0);
}

static std::vector<Zone> TwoShown() {
    return {MakeZone({400, 0, 560, 200}, L"", L"A"), MakeZone({1000, 0, 1160, 200}, L"", L"B")};
}

TEST(MoveWithZone, IconsFollowTheirZone) {
    FakeDesktop desk;
    desk.Add(L"in A", {416, 2});
    desk.Add(L"in B", {1016, 2});
    desk.Add(L"outside", {16, 2});
    auto shown = TwoShown();
    ZoneEditor e(shown);
    e.Move(0, -80, 300);
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"in A"), (Pt{336, 302}));
    EXPECT_EQ(desk.At(L"in B"), (Pt{1016, 2}));
    EXPECT_EQ(desk.At(L"outside"), (Pt{16, 2}));
}

TEST(MoveWithZone, NothingMovedMeansNoDesktopAccess) {
    FakeDesktop desk;
    desk.failReadAt = 1;
    auto shown = TwoShown();
    ZoneEditor e(shown);
    e.SetRect(0, {400, 0, 700, 300});                 // resize only
    e.Add(MakeZone({0, 0, 100, 100}, L"", L"new"));
    e.Zones()[2].moved = {50, 50};                    // a new zone has no icons to take along
    e.Remove(1);
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Ok);
    EXPECT_EQ(desk.reads, 0);
}

TEST(MoveWithZone, DeletedZoneLeavesIconsAlone) {
    FakeDesktop desk;
    desk.Add(L"in A", {416, 2});
    desk.Add(L"in B", {1016, 2});
    auto shown = TwoShown();
    ZoneEditor e(shown);
    e.Move(1, 40, 40);
    e.Remove(0);
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"in A"), (Pt{416, 2}));
    EXPECT_EQ(desk.At(L"in B"), (Pt{1056, 42}));
}

TEST(MoveWithZone, IconBelongsToTheTopmostZone) {
    FakeDesktop desk;
    desk.Add(L"shared", {516, 2});  // centre 540,50: inside both
    std::vector<Zone> shown{MakeZone({400, 0, 600, 200}, L""), MakeZone({500, 0, 700, 200}, L"")};
    ZoneEditor e(shown);
    e.Move(0, 0, 500);              // the lower zone moves; the icon is on the upper one
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"shared"), (Pt{516, 2}));
    EXPECT_EQ(desk.positions, 0);
}

TEST(MoveWithZone, AutoArrangeAndFailures) {
    auto shown = TwoShown();
    ZoneEditor e(shown);
    e.Move(0, 80, 0);

    FakeDesktop empty;
    empty.state.autoArrange = true;
    EXPECT_EQ(MoveIconsWithZones(empty, shown, e), ActionResult::Ok);  // nothing to move, nothing to complain about

    FakeDesktop desk;
    desk.Add(L"in A", {416, 2});
    desk.state.autoArrange = true;
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::AutoArrange);
    EXPECT_EQ(desk.At(L"in A"), (Pt{416, 2}));
    desk.state.autoArrange = false;
    desk.failPosition = true;
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Failed);
    desk.failPosition = false;
    desk.failReadAt = desk.reads + 1;
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Failed);
    desk.bump[L"in A"] = 5;
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e), ActionResult::Misplaced);
}
