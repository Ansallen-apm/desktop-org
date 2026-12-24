// Windows tests that need no Explorer desktop.
#include <gtest/gtest.h>
#include "autostart.h"
#include "config_store.h"
#include "rules.h"
#include "screen.h"
#include "strings.h"
#include "zone_painter.h"

class StoreTest : public ::testing::Test {
protected:
    std::wstring dir, path;
    void SetUp() override {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        dir = std::wstring(tmp) + L"DesktopOrgTest" + std::to_wstring(GetCurrentProcessId());
        path = dir + L"\\config.ini";
        Clean();
    }
    void TearDown() override { Clean(); }
    void Clean() {
        for (const wchar_t* s : {L"", L".v1.bak", L".corrupt.bak", L".tmp"}) DeleteFileW((path + s).c_str());
        RemoveDirectoryW(dir.c_str());
    }
    void WriteRaw(const std::string& s) {
        CreateDirectoryW(dir.c_str(), nullptr);
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD n; WriteFile(f, s.data(), DWORD(s.size()), &n, nullptr); CloseHandle(f);
    }
};

TEST_F(StoreTest, MissingThenRoundTrip) {
    ConfigStore s(path);
    EXPECT_EQ(s.Load().status, LoadedConfig::Missing);
    Zone z; z.rect = {-10, 20, 300, 400}; z.color = RGB(1, 2, 3); z.name = L"工作 – ünï"; z.rules = ParseRules(L".pdf,<folder>");
    ASSERT_TRUE(s.Save({z}));
    ASSERT_TRUE(s.Save({z}));  // replacing works too
    LoadedConfig c = s.Load();
    ASSERT_EQ(c.status, LoadedConfig::Loaded);
    ASSERT_EQ(c.zones.size(), 1u);
    EXPECT_EQ(c.zones[0].name, z.name);
    EXPECT_EQ(c.zones[0].rect, z.rect);
    EXPECT_EQ(c.zones[0].rules, z.rules);
    EXPECT_EQ(GetFileAttributesW((path + L".tmp").c_str()), INVALID_FILE_ATTRIBUTES);
}
TEST_F(StoreTest, ZeroZonesStayZero) {
    ConfigStore s(path);
    ASSERT_TRUE(s.Save({}));
    LoadedConfig c = s.Load();
    EXPECT_EQ(c.status, LoadedConfig::Loaded);
    EXPECT_TRUE(c.zones.empty());
}
TEST_F(StoreTest, UpgradesOldFileOnce) {
    WriteRaw("[Zones]\r\nCount=1\r\n[Zone0]\r\nName=Work\r\nLeft=100\r\nTop=100\r\nRight=400\r\nBottom=300\r\nColor=5\r\nExtensions=\r\n");
    LoadedConfig c = ConfigStore(path).Load();
    EXPECT_EQ(c.status, LoadedConfig::Upgraded);
    EXPECT_TRUE(c.rulesLost);
    EXPECT_NE(GetFileAttributesW((path + L".v1.bak").c_str()), INVALID_FILE_ATTRIBUTES);
    LoadedConfig again = ConfigStore(path).Load();
    EXPECT_EQ(again.status, LoadedConfig::Loaded);
    EXPECT_EQ(again.zones[0].rect, c.zones[0].rect);
}
TEST_F(StoreTest, CorruptFileIsBackedUp) {
    WriteRaw("garbage");
    EXPECT_EQ(ConfigStore(path).Load().status, LoadedConfig::Corrupt);
    EXPECT_NE(GetFileAttributesW((path + L".corrupt.bak").c_str()), INVALID_FILE_ATTRIBUTES);
}
TEST_F(StoreTest, SaveFailureIsReported) {
    EXPECT_FALSE(ConfigStore(dir + L"\\no\\such\\dir\\config.ini").Save({}));
}
TEST(Strings, AllTranslated) {
    for (int i = 0; i < int(S::Count); ++i) {
        SetChinese(false); EXPECT_GT(wcslen(T(S(i))), 0u);
        SetChinese(true);  EXPECT_GT(wcslen(T(S(i))), 0u);
    }
    EXPECT_EQ(Format(S::SortOverflow, {L"媒體", L"5"}), L"「媒體」尚有 5 個放不下。");
    SetChinese(false);
}
TEST(Screen, OffScreenZoneComesBack) {
    Box v = VirtualScreen(), b{v.right + 5000, v.bottom + 5000, v.right + 5200, v.bottom + 5100}, r = BringOnScreen(b);
    EXPECT_TRUE(v.Contains(r));
    EXPECT_EQ(r.Width(), 200);
    Box w = PrimaryWorkArea(), inside{w.left + 5, w.top + 5, w.left + 100, w.top + 100};
    EXPECT_EQ(BringOnScreen(inside), inside);
}
TEST(Painter, TitleIsReadable) {
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 200, 100);
    HGDIOBJ old = SelectObject(dc, bmp);
    PaintZoneBody(dc, {0, 32, 200, 100}, RGB(200, 100, 50));
    PaintZoneTitle(dc, {0, 0, 200, 32}, RGB(200, 100, 50), L"Media", 96);
    EXPECT_EQ(GetPixel(dc, 100, 60), RGB(200, 100, 50));
    EXPECT_EQ(GetPixel(dc, 0, 60), RGB(255, 255, 255));
    EXPECT_EQ(GetPixel(dc, 2, 2), RGB(120, 60, 30));
    int white = 0;
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 200; ++x) white += GetGValue(GetPixel(dc, x, y)) > 230;
    EXPECT_GT(white, 20);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); ReleaseDC(nullptr, screen);
}
TEST(Autostart, OnOff) {
    const wchar_t* name = L"DesktopOrgUnitTest";
    ASSERT_TRUE(SetAutostart(true, name));
    EXPECT_TRUE(IsAutostartOn(name));
    ASSERT_TRUE(SetAutostart(false, name));
    EXPECT_FALSE(IsAutostartOn(name));
    EXPECT_TRUE(SetAutostart(false, name));
}
