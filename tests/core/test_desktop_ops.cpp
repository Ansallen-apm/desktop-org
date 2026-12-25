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
    desk2.failLocate = true;  // the check after positioning fails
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
        bool Locate(const std::vector<int>& i, std::vector<Pt>& at, std::vector<char>& found) override {
            bool ok = FakeDesktop::Locate(i, at, found);
            if (locates == 1) state.icons.clear();  // gone right after the check saw it in the wrong place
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

// A second monitor right of the first, laid out with larger cells (as with a higher scaling).
static GridPart BigCells(bool exact = true) {
    GridPart p;
    p.area = {1920, 0, 3840, 1080};
    p.grid = Grid();
    p.grid.cellW = 120;
    p.grid.cellH = 150;
    p.grid.iconOffset = {24, 2};
    p.exact = exact;
    return p;
}
static ScreenInfo TwoSizes() {
    ScreenInfo s = PlainScreen();
    s.workArea = [](const Box& z) { return z.left + z.Width() / 2 < 1920 ? Box{0, 0, 1920, 1080} : Box{1920, 0, 3840, 1080}; };
    return s;
}

TEST(PerMonitorGrid, EachZoneUsesTheCellsOfItsMonitor) {
    FakeDesktop desk;
    desk.state.monitors = {BigCells()};
    for (int i = 0; i < 4; ++i) desk.Add(L"p" + std::to_wstring(i) + L".pdf", {16 + 80 * i, 902});
    for (int i = 0; i < 4; ++i) desk.Add(L"t" + std::to_wstring(i) + L".txt", {16 + 80 * i, 802});
    std::vector<Zone> zones{MakeZone({400, 0, 660, 300}, L".pdf", L"near"), MakeZone({1920, 0, 2180, 400}, L".txt", L"far")};
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, zones, TwoSizes(), false, r), ActionResult::Ok);
    EXPECT_EQ(r.placed, 8);
    EXPECT_EQ(desk.At(L"p0.pdf"), (Pt{416, 2}));
    EXPECT_EQ(desk.At(L"p1.pdf"), (Pt{496, 2}));
    EXPECT_EQ(desk.At(L"t0.txt"), (Pt{1944, 2}));     // 120 wide cells, icon 24 in
    EXPECT_EQ(desk.At(L"t1.txt"), (Pt{2064, 2}));
    EXPECT_EQ(desk.At(L"t2.txt"), (Pt{1944, 152}));   // only two columns fit; rows are 150 apart
    // sorting again moves nothing
    IconPositions before = desk.Positions();
    SortDesktop(desk, zones, TwoSizes(), false, r);
    EXPECT_EQ(desk.Positions(), before);
    EXPECT_TRUE(r.before.empty());
}

TEST(PerMonitorGrid, AnEstimatedGridIsMeasuredAndSortedAgain) {
    FakeDesktop exact, estimated;
    exact.state.monitors = {BigCells(true)};
    estimated.state.monitors = {BigCells(false)};
    for (FakeDesktop* d : {&exact, &estimated}) d->Add(L"a.txt", {16, 802});
    std::vector<Zone> zones{MakeZone({1920, 0, 2180, 400}, L".txt")};
    SortReport r1, r2;
    EXPECT_EQ(SortDesktop(exact, zones, TwoSizes(), false, r1), ActionResult::Ok);
    EXPECT_EQ(SortDesktop(estimated, zones, TwoSizes(), false, r2), ActionResult::Ok);
    EXPECT_GT(estimated.reads, exact.reads);          // looked again after placing
    EXPECT_EQ(estimated.At(L"a.txt"), exact.At(L"a.txt"));
    EXPECT_EQ(r2.before.at(L"C:\\Desktop\\a.txt"), (Pt{16, 802}));  // undo goes back to the very first position
    // a zone on a monitor whose grid is known needs no second look
    FakeDesktop other;
    other.state.monitors = {BigCells(false)};
    other.Add(L"a.txt", {16, 802});
    SortReport r3;
    SortDesktop(other, {MakeZone({400, 0, 660, 300}, L".txt")}, TwoSizes(), false, r3);
    EXPECT_EQ(other.reads, exact.reads);
}

TEST(PerMonitorGrid, AZoneMovedToOtherCellsHasItsIconsLaidOutAgain) {
    FakeDesktop desk;
    desk.state.monitors = {BigCells()};
    desk.state.grid.snap = true;
    desk.Add(L"one", {416, 2});
    desk.Add(L"two", {496, 2});
    desk.Add(L"three", {416, 102});
    desk.Add(L"already there", {2064, 2});            // second cell of the place the zone lands on
    desk.Add(L"elsewhere", {16, 2});
    std::vector<Zone> shown{MakeZone({400, 0, 660, 300}, L"", L"A")};
    ZoneEditor e(shown);
    e.Move(0, 1520, 0);                               // to 1920..2180 on the other monitor
    const ScreenInfo screen = TwoSizes();
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e, &screen), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"one"), (Pt{1944, 2}));        // reading order, on the 120x150 grid, around what is there
    EXPECT_EQ(desk.At(L"two"), (Pt{1944, 152}));
    EXPECT_EQ(desk.At(L"three"), (Pt{2064, 152}));
    EXPECT_EQ(desk.At(L"already there"), (Pt{2064, 2}));
    EXPECT_EQ(desk.At(L"elsewhere"), (Pt{16, 2}));

    // without screen information, or between monitors with the same cells, icons keep their distances
    FakeDesktop plain;
    plain.Add(L"one", {416, 2});
    ZoneEditor e2(shown);
    e2.Move(0, 1520, 0);
    EXPECT_EQ(MoveIconsWithZones(plain, shown, e2, &screen), ActionResult::Ok);
    EXPECT_EQ(plain.At(L"one"), (Pt{1936, 2}));
}

TEST(PerMonitorGrid, MoveStepsAndAlignmentFollowTheMonitor) {
    DesktopSnapshot d;
    d.grid = Grid();
    d.grid.snap = true;
    d.monitors = {BigCells()};
    d.monitors[0].grid.snap = true;
    d.icons = {Icon(L"near", {416, 2}), Icon(L"far", {1944, 2})};
    std::vector<Zone> shown{MakeZone({400, 0, 660, 300}, L"", L"A"), MakeZone({1920, 0, 2180, 400}, L"", L"B")};
    std::vector<Pt> steps = MoveSteps(d, shown);
    EXPECT_EQ(steps[0], (Pt{80, 100}));
    EXPECT_EQ(steps[1], (Pt{120, 150}));
    ZoneEditor e(shown);
    e.Zones()[0].moveStep = steps[0];
    e.Move(0, 1600, 100);
    AlignMovedZones(d, shown, TwoSizes(), e);         // other cell size: left to the re-layout
    EXPECT_EQ(e.Zones()[0].moved, (Pt{1600, 100}));
}

TEST(PerMonitorGrid, AZoneAcrossTwoMonitorsUsesOnlyTheOneItIsMostlyOn) {
    FakeDesktop desk;
    desk.state.monitors = {BigCells()};
    for (int i = 0; i < 6; ++i) desk.Add(L"t" + std::to_wstring(i) + L".txt", {16 + 80 * i, 802});
    // 240 wide on the first monitor, 100 on the second: icons only go on the first
    std::vector<Zone> zones{MakeZone({1680, 0, 2020, 300}, L".txt")};
    SortReport r;
    SortDesktop(desk, zones, TwoSizes(), false, r);
    EXPECT_EQ(r.placed, 6);
    for (int i = 0; i < 6; ++i) EXPECT_LE(desk.At(L"t" + std::to_wstring(i) + L".txt").x + 64, 1920) << i;
    EXPECT_EQ(desk.At(L"t3.txt"), (Pt{1696, 102}));   // three columns of 80, then the next row
}

TEST(PerMonitorGrid, AnEstimatedPrimaryGridAlsoGetsASecondLook) {
    FakeDesktop exact, estimated;
    estimated.state.gridExact = false;
    for (FakeDesktop* d : {&exact, &estimated}) d->Add(L"a.txt", {16, 802});
    std::vector<Zone> zones{MakeZone({400, 0, 660, 300}, L".txt")};
    SortReport r;
    SortDesktop(exact, zones, PlainScreen(), false, r);
    SortDesktop(estimated, zones, PlainScreen(), false, r);
    EXPECT_GT(estimated.reads, exact.reads);
    EXPECT_EQ(estimated.At(L"a.txt"), exact.At(L"a.txt"));
}

TEST(PerMonitorGrid, AMovedZoneIsLaidOutOnceMoreWhenItsNewGridWasEstimated) {
    FakeDesktop exact, estimated;
    exact.state.monitors = {BigCells(true)};
    estimated.state.monitors = {BigCells(false)};
    std::vector<Zone> shown{MakeZone({400, 0, 660, 300}, L"", L"A")};
    const ScreenInfo screen = TwoSizes();
    for (FakeDesktop* d : {&exact, &estimated}) {
        d->Add(L"one", {416, 2});
        d->Add(L"two", {496, 2});
        ZoneEditor e(shown);
        e.Move(0, 1520, 0);
        EXPECT_EQ(MoveIconsWithZones(*d, shown, e, &screen), ActionResult::Ok);
        EXPECT_EQ(d->At(L"one"), (Pt{1944, 2}));
        EXPECT_EQ(d->At(L"two"), (Pt{2064, 2}));
    }
    EXPECT_GT(estimated.reads, exact.reads);
}

TEST(MoveWithZone, AZoneLaidOutAgainAvoidsIconsOfAnotherMovedZone) {
    FakeDesktop desk;
    desk.state.monitors = {BigCells()};
    desk.Add(L"from near", {416, 2});                 // zone A goes to the other monitor: laid out again
    desk.Add(L"from far", {2064, 152});               // zone B moves within that monitor, onto A's first cell
    std::vector<Zone> shown{MakeZone({400, 0, 660, 300}, L"", L"A"), MakeZone({2040, 150, 2300, 450}, L"", L"B")};
    ZoneEditor e(shown);
    e.Move(0, 1520, 0);
    e.Move(1, -120, -150);
    const ScreenInfo screen = TwoSizes();
    EXPECT_EQ(MoveIconsWithZones(desk, shown, e, &screen), ActionResult::Ok);
    EXPECT_EQ(desk.At(L"from far"), (Pt{1944, 2}));
    EXPECT_EQ(desk.At(L"from near"), (Pt{2064, 2}));  // the next free cell
}

TEST(Sort, ChecksOnlyTheIconsItMoved) {
    FakeDesktop desk;
    for (int i = 0; i < 50; ++i) desk.Add(L"other" + std::to_wstring(i) + L".txt", {16, 2 + 100 * i});
    desk.Add(L"a.pdf", {96, 902});
    SortReport r;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.reads, 1);     // the desktop is read once; afterwards only the moved icon is looked at
    EXPECT_EQ(desk.locates, 1);
    desk.reads = desk.locates = 0;
    EXPECT_EQ(SortDesktop(desk, PdfZone(), PlainScreen(), false, r), ActionResult::Ok);
    EXPECT_EQ(desk.reads, 1);     // nothing to move: nothing to check
    EXPECT_EQ(desk.locates, 0);
}
