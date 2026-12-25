#include "helpers.h"
#include <cwchar>

using Text = EnglishText;

static std::set<wchar_t> Placeholders(const wchar_t* s) {
    std::set<wchar_t> r;
    for (; s[0] && s[1] && s[2]; ++s) if (s[0] == L'{' && s[2] == L'}' && s[1] >= L'0' && s[1] <= L'9') r.insert(s[1]);
    return r;
}

TEST_F(Text, EveryStringExistsInBothLanguages) {
    for (int i = 0; i < int(S::Count); ++i) {
        SetChinese(false);
        std::wstring en = T(S(i));
        SetChinese(true);
        std::wstring zh = T(S(i));
        EXPECT_FALSE(en.empty()) << i;
        EXPECT_FALSE(zh.empty()) << i;
        EXPECT_EQ(Placeholders(en.c_str()), Placeholders(zh.c_str())) << "placeholders differ for string " << i;
        // a menu shortcut letter or key hint must not get lost in translation
        EXPECT_EQ(en.find(L'&') == std::wstring::npos, zh.find(L'&') == std::wstring::npos) << i;
        EXPECT_EQ(en.find(L'\t') == std::wstring::npos, zh.find(L'\t') == std::wstring::npos) << i;
    }
}

TEST_F(Text, Format) {
    EXPECT_EQ(Format(S::SortDone, {L"12"}), L"Sorted 12 icon(s).");
    EXPECT_EQ(Format(S::SortOverflow, {L"Media", L"5"}), L"5 did not fit in \"Media\".");  // arguments in any order
    EXPECT_EQ(Format(S::SortDone, {}), L"Sorted {0} icon(s).");                                // missing argument stays visible
    EXPECT_EQ(Format(S::SortDone, {L"{0}"}), L"Sorted {0} icon(s).");                          // no recursive expansion
    EXPECT_EQ(Format(S::MenuExit, {L"unused"}), L"E&xit");
    SetChinese(true);
    EXPECT_EQ(Format(S::SortOverflow, {L"媒體", L"5"}), L"「媒體」尚有 5 個放不下。");
}

TEST_F(Text, SortSummary) {
    std::vector<Zone> zones{MakeZone({}, L"", L"Docs"), MakeZone({}, L"", L"Media")};
    SortReport r;
    r.overflow = {0, 0};

    Summary s = SortSummary(ActionResult::Ok, r, zones);
    EXPECT_EQ(s.text, L"No icon matches your rules.");
    EXPECT_EQ(s.level, Level::Info);

    r.placed = 32;
    s = SortSummary(ActionResult::Ok, r, zones);
    EXPECT_EQ(s.text, L"Sorted 32 icon(s).");
    EXPECT_EQ(s.level, Level::Info);

    r.overflow = {0, 5};
    s = SortSummary(ActionResult::Ok, r, zones);
    EXPECT_EQ(s.text, L"Sorted 32 icon(s).\n5 did not fit in \"Media\".");
    EXPECT_EQ(s.level, Level::Warning);

    r.placed = 0;
    r.overflow = {2, 1};
    s = SortSummary(ActionResult::Misplaced, r, zones);
    EXPECT_EQ(s.text, L"Sorted 0 icon(s).\n2 did not fit in \"Docs\".\n1 did not fit in \"Media\".\nWindows placed some icons elsewhere.");
    EXPECT_EQ(s.level, Level::Warning);

    s = SortSummary(ActionResult::Failed, r, zones);
    EXPECT_EQ(s.level, Level::Error);
    EXPECT_FALSE(s.text.empty());
    EXPECT_TRUE(SortSummary(ActionResult::AutoArrange, r, zones).text.empty());

    r.overflow = {0, 0, 9};  // more entries than zones must not crash
    EXPECT_EQ(SortSummary(ActionResult::Ok, r, zones).text, L"No icon matches your rules.");

    SetChinese(true);
    r.placed = 32;
    r.overflow = {0, 5};
    EXPECT_EQ(SortSummary(ActionResult::Ok, r, zones).text, L"已歸類 32 個圖示。\n「Media」尚有 5 個放不下。");
}

TEST_F(Text, UndoSummary) {
    EXPECT_EQ(UndoSummary(ActionResult::Ok, 4).text, L"Restored 4 icon(s).");
    EXPECT_EQ(UndoSummary(ActionResult::Ok, 4).level, Level::Info);
    EXPECT_EQ(UndoSummary(ActionResult::Misplaced, 4).level, Level::Warning);
    EXPECT_NE(UndoSummary(ActionResult::Misplaced, 4).text.find(L"Restored 4"), std::wstring::npos);
    EXPECT_EQ(UndoSummary(ActionResult::Failed, 0).level, Level::Error);
    EXPECT_EQ(UndoSummary(ActionResult::AutoArrange, 0).level, Level::Warning);
}

TEST_F(Text, MoveSummary) {
    EXPECT_TRUE(MoveSummary(ActionResult::Ok).text.empty());
    EXPECT_EQ(MoveSummary(ActionResult::AutoArrange).level, Level::Warning);
    EXPECT_EQ(MoveSummary(ActionResult::Failed).level, Level::Error);
    EXPECT_EQ(MoveSummary(ActionResult::Misplaced).level, Level::Warning);
    EXPECT_FALSE(MoveSummary(ActionResult::Failed).text.empty());
}

TEST_F(Text, DefaultZones) {
    for (int dpi : {96, 120, 144, 192}) {
        Box work{0, 0, 1920 * dpi / 96, 1040 * dpi / 96};
        std::vector<Zone> z = MakeDefaultZones(work, dpi);
        ASSERT_EQ(z.size(), 2u);
        EXPECT_TRUE(work.Contains(z[0].rect)) << dpi;
        EXPECT_TRUE(work.Contains(z[1].rect)) << dpi;
        EXPECT_FALSE(z[0].rect.Intersects(z[1].rect)) << dpi;
        EXPECT_EQ(z[0].rect.Width(), 340 * dpi / 96);
        EXPECT_GT(z[0].rect.left, work.Width() / 2);  // on the right: Windows fills the left with new icons
        EXPECT_FALSE(z[0].rules.empty());
        for (const auto& rule : z[1].rules) EXPECT_EQ(FindRuleOwner(z, rule), 1) << "rule used twice";
        EXPECT_NE(z[0].color, z[1].color);
    }
    EXPECT_EQ(MakeDefaultZones({0, 0, 1920, 1040}, 96)[0].name, L"Documents");
    SetChinese(true);
    EXPECT_EQ(MakeDefaultZones({0, 0, 1920, 1040}, 96)[0].name, L"文件");
}

TEST_F(Text, DefaultZonesOnASmallOrOffsetScreen) {
    Box small{-800, 100, -160, 580};  // 640x480 monitor on the left
    std::vector<Zone> z = MakeDefaultZones(small, 96);
    EXPECT_TRUE(small.Contains(z[0].rect));
    EXPECT_TRUE(small.Contains(z[1].rect));
    EXPECT_FALSE(z[0].rect.Intersects(z[1].rect));
    Box tiny{0, 0, 100, 100};
    z = MakeDefaultZones(tiny, 96);
    EXPECT_GE(z[0].rect.Width(), 60);   // never smaller than the editor's minimum
    EXPECT_GE(z[0].rect.Height(), 60);
}

TEST(DiagnosticsText, DescribesTheMachineWithoutNames) {
    Diagnostics d;
    d.version = L"9.8.7";
    d.windows = L"10.0 build 26100";
    d.language = L"zh-TW";
    d.config = L"loaded";
    d.monitors = {0, 0, 1920, 1080, 0, 0, 1920, 1040, 96, 1920, 0, 3840, 1080, 1920, 0, 3840, 1040, 144};
    d.desktopRead = true;
    d.desktop.grid = Grid();
    d.desktop.grid.snap = true;
    GridPart part;
    part.area = {1920, 0, 3840, 1080};
    part.grid = Grid();
    part.grid.cellW = 120;
    part.exact = false;
    d.desktop.monitors = {part};
    d.desktop.icons = {Icon(L"secret plan.pdf", {416, 2}), Icon(L"other.txt", {16, 2})};
    d.listDpi = 96;
    d.zones = {MakeZone({400, 0, 660, 300}, L".pdf, .txt", L"Private zone")};
    d.behindIcons = false;
    const std::wstring t = DiagnosticsText(d);
    for (const wchar_t* expected : {L"DesktopOrg 9.8.7", L"Windows 10.0 build 26100, language zh-TW", L"OVER the icons",
                                    L"Monitor 2: 1920,0 1920x1080, work area 1920,0 1920x1040, 150%", L"Desktop: 2 icons, align to grid on",
                                    L"grid: cell 80x100, icon at 16,2", L"cell 120x100, icon at 16,2 (estimated)",
                                    L"Zone 1: 400,0 260x300, 2 rules, 1 icons"})
        EXPECT_NE(t.find(expected), std::wstring::npos) << std::string(expected, expected + wcslen(expected)) << "\n" << std::string(t.begin(), t.end());
    EXPECT_EQ(t.find(L"secret"), std::wstring::npos);
    EXPECT_EQ(t.find(L"Private"), std::wstring::npos);
    EXPECT_EQ(t.find(L".pdf"), std::wstring::npos);

    Diagnostics none;
    EXPECT_NE(DiagnosticsText(none).find(L"could NOT be read"), std::wstring::npos);
}

TEST_F(EnglishText, UndoExplainsAutoArrange) {
    Summary s = UndoSummary(ActionResult::AutoArrange, 0);
    EXPECT_NE(s.text.find(L"Auto arrange"), std::wstring::npos);
    EXPECT_EQ(s.level, Level::Warning);
    EXPECT_EQ(UndoSummary(ActionResult::Failed, 0).level, Level::Error);
}
