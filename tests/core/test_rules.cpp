#include "helpers.h"

TEST(Model, BoxGeometry) {
    Box b{10, 20, 110, 220};
    EXPECT_EQ(b.Width(), 100);
    EXPECT_EQ(b.Height(), 200);
    EXPECT_TRUE(b.Contains(Pt{10, 20}));
    EXPECT_FALSE(b.Contains(Pt{110, 20}));   // right and bottom edges are outside
    EXPECT_FALSE(b.Contains(Pt{10, 220}));
    EXPECT_TRUE(b.Contains(Box{10, 20, 110, 220}));
    EXPECT_FALSE(b.Contains(Box{9, 20, 50, 50}));
    EXPECT_TRUE(b.Intersects(Box{100, 200, 300, 300}));
    EXPECT_FALSE(b.Intersects(Box{110, 20, 200, 220}));  // touching is not overlapping
    EXPECT_EQ(b.Offset(-10, 5), (Box{0, 25, 100, 225}));
    EXPECT_TRUE((Pt{1, 2}) == (Pt{1, 2}));
    EXPECT_TRUE((Pt{1, 2}) != (Pt{2, 1}));
}

TEST(Rules, ToLowerAndTrim) {
    EXPECT_EQ(ToLower(L"AbC.PDF"), L"abc.pdf");
    EXPECT_EQ(Trim(L"  a b \t\r\n"), L"a b");
    EXPECT_EQ(Trim(L"\x3000全形\x3000"), L"全形");
    EXPECT_EQ(Trim(L" \t "), L"");
    EXPECT_EQ(Trim(L""), L"");
}

TEST(Rules, Extension) {
    EXPECT_EQ(GetExtension(L"document.pdf"), L".pdf");
    EXPECT_EQ(GetExtension(L"image.JPG"), L".jpg");
    EXPECT_EQ(GetExtension(L"archive.tar.gz"), L".gz");
    EXPECT_EQ(GetExtension(L"報價.xlsx"), L".xlsx");
    EXPECT_EQ(GetExtension(L".gitignore"), L".gitignore");
    EXPECT_EQ(GetExtension(L"no_extension"), L"");
    EXPECT_EQ(GetExtension(L"trailing."), L"");
    EXPECT_EQ(GetExtension(L""), L"");
}

TEST(Rules, ShortcutExtensions) {
    EXPECT_TRUE(IsShortcutExtension(L".lnk"));
    EXPECT_TRUE(IsShortcutExtension(L".url"));
    EXPECT_FALSE(IsShortcutExtension(L".exe"));
    EXPECT_FALSE(IsShortcutExtension(L""));
}

TEST(Rules, ParseNormalizes) {
    EXPECT_EQ(ParseRules(L" .PDF, jpg;*.png，.pdf  、 .doc"), (Strs{L".pdf", L".jpg", L".png", L".doc"}));
    EXPECT_EQ(ParseRules(L".pdf\r\n.jpg\t.png；.gif"), (Strs{L".pdf", L".jpg", L".png", L".gif"}));
    EXPECT_EQ(ParseRules(L".tar.gz"), Strs{L".gz"});  // only the last extension is ever matched
    EXPECT_EQ(ParseRules(L"<folder>, <SHORTCUT>, <Folder>"), (Strs{kFolderRule, kShortcutRule}));
    EXPECT_TRUE(ParseRules(L"").empty());
    EXPECT_TRUE(ParseRules(L" , ;").empty());
}

TEST(Rules, ParseReportsInvalid) {
    Strs bad;
    EXPECT_EQ(ParseRules(L".pdf, a/b, <x>, ., c:\\d, e?f, *", &bad), Strs{L".pdf"});
    EXPECT_EQ(bad, (Strs{L"a/b", L"<x>", L".", L"c:\\d", L"e?f", L"*"}));
    EXPECT_EQ(ParseRules(L"a/b"), Strs{});  // no crash without the output list
}

TEST(Rules, JoinAndParseRoundTrip) {
    Strs rules{L".pdf", kFolderRule, L".jpg", kShortcutRule};
    EXPECT_EQ(JoinRules(rules), L".pdf, <folder>, .jpg, <shortcut>");
    EXPECT_EQ(ParseRules(JoinRules(rules)), rules);
    EXPECT_EQ(JoinRules({}), L"");
}

TEST(Rules, RuleOwner) {
    std::vector<Zone> z{MakeZone({}, L".a,.b"), MakeZone({}, L".b,.c")};
    EXPECT_EQ(FindRuleOwner(z, L".a"), 0);
    EXPECT_EQ(FindRuleOwner(z, L".b"), 0);  // first zone wins
    EXPECT_EQ(FindRuleOwner(z, L".c"), 1);
    EXPECT_EQ(FindRuleOwner(z, L".d"), -1);
    EXPECT_EQ(FindRuleOwner({}, L".a"), -1);
}

TEST(Rules, TargetZone) {
    std::vector<Zone> z{MakeZone({}, L".doc"), MakeZone({}, L".docx"), MakeZone({}, L"<folder>, <shortcut>"), MakeZone({}, L".url")};
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.doc"), 0);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.DOCX"), 1);     // .doc does not swallow .docx
    EXPECT_EQ(FindTargetZone(z, ItemKind::Folder, L"folder.doc"), 2); // a folder is never matched by extension
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"Chrome.lnk"), 2);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"site.url"), 3);   // explicit extension beats the shortcut rule
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"README"), -1);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.xyz"), -1);
    EXPECT_EQ(FindTargetZone(z, ItemKind::System, L"x.doc"), -1);
}

TEST(Rules, NoFolderOrShortcutRule) {
    std::vector<Zone> z{MakeZone({}, L".pdf")};
    EXPECT_EQ(FindTargetZone(z, ItemKind::Folder, L"dir"), -1);
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"a.lnk"), -1);
}

TEST(Rules, CaseIsFoldedBeyondAscii) {
    EXPECT_EQ(ToLower(L"ABC.\u00C4\u00D6\u00DC"), L"abc.\u00E4\u00F6\u00FC");   // German
    EXPECT_EQ(ToLower(L"\u00D7\u00DF\u00F7"), L"\u00D7\u00DF\u00F7");             // signs and sharp s stay
    EXPECT_EQ(ToLower(L"\u0141\u015A\u017B\u0178"), L"\u0142\u015B\u017C\u00FF"); // Polish, Y with diaeresis
    EXPECT_EQ(ToLower(L"\u0391\u03A9"), L"\u03B1\u03C9");                         // Greek
    EXPECT_EQ(ToLower(L"\u0410\u042F\u0401"), L"\u0430\u044F\u0451");           // Cyrillic
    EXPECT_EQ(ToLower(L"\u5831\u50F9.PDF"), L"\u5831\u50F9.pdf");                 // Chinese is untouched
    std::vector<Zone> z{MakeZone({0, 0, 10, 10}, {L".\u00E4b"})};
    EXPECT_EQ(FindTargetZone(z, ItemKind::File, L"x.\u00C4B"), 0);
}
