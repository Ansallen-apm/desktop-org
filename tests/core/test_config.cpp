#include "helpers.h"

static const wchar_t kHead2[] = L"[Zones]\nVersion=2\n";
static std::wstring ZoneText(int i, const std::wstring& body) { return L"[Zone" + std::to_wstring(i) + L"]\n" + body + L"\n"; }
static const wchar_t kRect[] = L"Left=0\nTop=0\nRight=100\nBottom=100";

TEST(Config, RoundTrip) {
    std::wstring many;
    for (int i = 0; i < 100; ++i) many += L".ext" + std::to_wstring(i) + L",";  // far beyond the old 127 character limit
    std::vector<Zone> in{MakeZone({-1920, -100, -1500, 300}, many, L"工作=[1]; x"),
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
    EXPECT_EQ(out[0].rules.size(), 100u);
}

TEST(Config, ZeroZonesIsValid) {
    std::vector<Zone> out{MakeZone({}, L"")};
    EXPECT_EQ(ParseConfig(SerializeConfig({}), out), ConfigStatus::Ok);
    EXPECT_TRUE(out.empty());
}

TEST(Config, NameCannotBreakTheFile) {
    std::vector<Zone> in{MakeZone({0, 0, 100, 100}, L".a", L"  line1\r\n[Zone9]\nLeft=5  "), MakeZone({0, 0, 50, 50}, L".b", L"")};
    std::vector<Zone> out;
    ASSERT_EQ(ParseConfig(SerializeConfig(in), out), ConfigStatus::Ok);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].name, L"line1  [Zone9] Left=5");
    EXPECT_EQ(out[0].rect, in[0].rect);
    EXPECT_EQ(out[1].name, L"");
}

TEST(Config, LegacyFile) {
    const wchar_t* old = L"[Zones]\r\nCount=2\r\n[Zone0]\r\nName=Work\r\nLeft=100\r\nTop=100\r\nRight=400\r\nBottom=300\r\nColor=255\r\nExtensions=.pdf, .doc\r\n"
                         L"[Zone1]\r\nName=B\r\nLeft=500\r\nTop=100\r\nRight=800\r\nBottom=300\r\nColor=1\r\nExtensions=.PDF, .jpg\r\n";
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(old, z), ConfigStatus::Legacy);
    ASSERT_EQ(z.size(), 2u);
    EXPECT_EQ(z[0].name, L"Work");
    EXPECT_EQ(z[0].color, 255u);
    EXPECT_EQ(z[0].rules, (Strs{L".pdf", L".doc"}));
    EXPECT_EQ(z[1].rules, Strs{L".jpg"});  // a duplicate stays with the first zone
    EXPECT_FALSE(LostAllRules(z));
}

TEST(Config, LegacyCoordinates) {
    std::vector<Zone> z{MakeZone({100, 100, 400, 300}, L"")};
    auto at96 = z;
    ConvertLegacyCoordinates(at96, {0, 0}, 96);
    EXPECT_EQ(at96[0].rect, z[0].rect);
    ConvertLegacyCoordinates(z, {-1920, 40}, 144);  // 150 %, second monitor on the left
    EXPECT_EQ(z[0].rect, (Box{-1770, 190, -1320, 490}));
}

TEST(Config, LostAllRules) {
    EXPECT_FALSE(LostAllRules({}));
    EXPECT_TRUE(LostAllRules({MakeZone({}, L""), MakeZone({}, L"")}));
    EXPECT_FALSE(LostAllRules({MakeZone({}, L""), MakeZone({}, L".a")}));
}

TEST(Config, ToleratesFormatting) {
    std::wstring text = L"; comment\n\n  [ZONES]  \n version = 2 \nCOUNT=1\n[zone0]\nNAME = My Zone \nleft=1\nTOP=2\nRight=101\nbottom=102\ncolor=7\nextensions= PDF , .jpg\nunknown=1\nno equals sign\n";
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(text, z), ConfigStatus::Ok);
    ASSERT_EQ(z.size(), 1u);
    EXPECT_EQ(z[0].name, L"My Zone");
    EXPECT_EQ(z[0].rect, (Box{1, 2, 101, 102}));
    EXPECT_EQ(z[0].color, 7u);
    EXPECT_EQ(z[0].rules, (Strs{L".pdf", L".jpg"}));
}

TEST(Config, MissingOptionalKeys) {
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(std::wstring(kHead2) + L"Count=1\n" + ZoneText(0, kRect), z), ConfigStatus::Ok);
    ASSERT_EQ(z.size(), 1u);
    EXPECT_EQ(z[0].name, L"");
    EXPECT_EQ(z[0].color, 0u);
    EXPECT_TRUE(z[0].rules.empty());
}

TEST(Config, ColorIsMaskedTo24Bits) {
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(std::wstring(kHead2) + L"Count=1\n" + ZoneText(0, std::wstring(kRect) + L"\nColor=4294967295"), z), ConfigStatus::Ok);
    EXPECT_EQ(z[0].color, 0xFFFFFFu);
}

TEST(Config, BadZonesAreSkippedGoodOnesKept) {
    std::wstring text = std::wstring(kHead2) + L"Count=7\n" +
        ZoneText(0, L"Name=inverted\nLeft=50\nTop=0\nRight=10\nBottom=100") +
        ZoneText(1, L"Name=no bottom\nLeft=0\nTop=0\nRight=10") +
        ZoneText(2, L"Name=text\nLeft=abc\nTop=0\nRight=10\nBottom=10") +
        ZoneText(3, L"Name=huge\nLeft=0\nTop=0\nRight=99999999\nBottom=10") +
        ZoneText(4, L"Name=empty value\nLeft=\nTop=0\nRight=10\nBottom=10") +
        ZoneText(6, std::wstring(L"Name=good\n") + kRect);  // section 5 is missing altogether
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(text, z), ConfigStatus::Ok);
    ASSERT_EQ(z.size(), 1u);
    EXPECT_EQ(z[0].name, L"good");
}

TEST(Config, SectionsBeyondCountAreIgnored) {
    std::vector<Zone> z;
    ASSERT_EQ(ParseConfig(std::wstring(kHead2) + L"Count=1\n" + ZoneText(0, kRect) + ZoneText(1, kRect), z), ConfigStatus::Ok);
    EXPECT_EQ(z.size(), 1u);
}

TEST(Config, SkippedZonesAreCounted) {
    std::vector<Zone> z;
    int skipped = -1;
    std::wstring text = std::wstring(kHead2) + L"Count=3\n" + ZoneText(0, kRect) + ZoneText(1, L"Left=9\nTop=0\nRight=1\nBottom=5");
    ASSERT_EQ(ParseConfig(text, z, &skipped), ConfigStatus::Ok);  // zone 1 is inside out, zone 2 is missing
    EXPECT_EQ(z.size(), 1u);
    EXPECT_EQ(skipped, 2);
    ASSERT_EQ(ParseConfig(std::wstring(kHead2) + L"Count=1\n" + ZoneText(0, kRect), z, &skipped), ConfigStatus::Ok);
    EXPECT_EQ(skipped, 0);
}
TEST(Config, Invalid) {
    std::vector<Zone> z{MakeZone({}, L"")};
    EXPECT_EQ(ParseConfig(L"", z), ConfigStatus::Invalid);
    EXPECT_TRUE(z.empty());
    EXPECT_EQ(ParseConfig(L"hello\n[Zones]\nCount=abc", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=2", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nCount=-1", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nCount=1001", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nCount=1 2", z), ConfigStatus::Invalid);
    // zones announced but none usable: treat as damaged rather than silently showing nothing
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=2\nCount=1\n[Zone0]\nLeft=9\nTop=0\nRight=1\nBottom=5", z), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"Count=1\n[Zone0]\nLeft=0\nTop=0\nRight=1\nBottom=5", z), ConfigStatus::Invalid);  // key outside [Zones]
}

TEST(Config, LegacyWithZeroZones) {
    std::vector<Zone> z;
    EXPECT_EQ(ParseConfig(L"[Zones]\nCount=0\n", z), ConfigStatus::Legacy);
    EXPECT_TRUE(z.empty());
}

TEST(Config, ADamagedVersionLineIsNotAnOldFile) {
    std::vector<Zone> out;
    const std::wstring zone = L"[Zone0]\nLeft=0\nTop=0\nRight=100\nBottom=100\n";
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=x\nCount=1\n" + zone, out), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=2x\nCount=1\n" + zone, out), ConfigStatus::Invalid);
    EXPECT_EQ(ParseConfig(L"[Zones]\nCount=1\n" + zone, out), ConfigStatus::Legacy);  // version 1 had no such line
    EXPECT_EQ(ParseConfig(L"[Zones]\nVersion=2\nCount=1\n" + zone + L"Color=12x\n", out), ConfigStatus::Ok);
    EXPECT_EQ(out[0].color, 0u);  // junk is not read as a number
}

TEST(Config, AVeryLongRuleListLoadsQuickly) {
    std::wstring rules;
    for (int i = 0; i < 60000; ++i) rules += L".e" + std::to_wstring(i) + L",";
    std::vector<Zone> out;
    ASSERT_EQ(ParseConfig(L"[Zones]\nVersion=2\nCount=2\n[Zone0]\nLeft=0\nTop=0\nRight=100\nBottom=100\nExtensions=" + rules +
                          L"\n[Zone1]\nLeft=0\nTop=0\nRight=100\nBottom=100\nExtensions=" + rules + L"\n", out), ConfigStatus::Ok);
    EXPECT_EQ(out[0].rules.size(), 60000u);
    EXPECT_TRUE(out[1].rules.empty());  // all taken by the first zone
}
