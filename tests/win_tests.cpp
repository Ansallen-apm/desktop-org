// Windows tests that need no Explorer desktop.
#include <gtest/gtest.h>
#include "autostart.h"
#include "config_store.h"
#include "rules.h"
#include "screen.h"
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
TEST_F(StoreTest, UpgradeKeepsRulesAndScalesToTheScreen) {
    WriteRaw("[Zones]\r\nCount=1\r\n[Zone0]\r\nName=Work\r\nLeft=96\r\nTop=96\r\nRight=384\r\nBottom=288\r\nColor=5\r\nExtensions=.PDF, .doc\r\n");
    LoadedConfig c = ConfigStore(path).Load();
    ASSERT_EQ(c.status, LoadedConfig::Upgraded);
    EXPECT_FALSE(c.rulesLost);
    EXPECT_EQ(c.zones[0].rules, (std::vector<std::wstring>{L".pdf", L".doc"}));
    const int dpi = int(GetDpiForSystem());
    const Box v = VirtualScreen();
    EXPECT_EQ(c.zones[0].rect, (Box{v.left + dpi, v.top + dpi, v.left + 4 * dpi, v.top + 3 * dpi}));
}
TEST_F(StoreTest, EmptyFileIsCorrupt) {
    WriteRaw("");
    EXPECT_EQ(ConfigStore(path).Load().status, LoadedConfig::Corrupt);
}
TEST(Store, DefaultPathIsUnderAppData) {
    std::wstring p = ConfigStore::DefaultPath();
    EXPECT_NE(p.find(L"\\DesktopOrg\\config.ini"), std::wstring::npos);
    EXPECT_GT(p.size(), 30u);
}
TEST_F(StoreTest, CorruptFileIsBackedUp) {
    WriteRaw("garbage");
    EXPECT_EQ(ConfigStore(path).Load().status, LoadedConfig::Corrupt);
    EXPECT_NE(GetFileAttributesW((path + L".corrupt.bak").c_str()), INVALID_FILE_ATTRIBUTES);
}
TEST_F(StoreTest, EarlierBackupsAreNotReplaced) {
    WriteRaw("first");
    ConfigStore store(path);
    LoadedConfig one = store.Load();
    WriteRaw("second");
    LoadedConfig two = store.Load();
    EXPECT_EQ(one.backup, path + L".corrupt.bak");
    EXPECT_EQ(two.backup, path + L".corrupt.bak.2");
    HANDLE f = CreateFileW(one.backup.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    char text[8] = "";
    DWORD n = 0;
    ReadFile(f, text, 5, &n, nullptr);
    CloseHandle(f);
    EXPECT_STREQ(text, "first");
}
TEST_F(StoreTest, LockedFileIsNeverReplaced) {
    ConfigStore store(path);
    Zone z;
    z.name = L"Keep";
    z.rect = {10, 10, 300, 300};
    ASSERT_TRUE(store.Save({z}));
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);  // no sharing
    ASSERT_NE(lock, INVALID_HANDLE_VALUE);
    LoadedConfig c = store.Load();
    CloseHandle(lock);
    EXPECT_EQ(c.status, LoadedConfig::Unreadable);
    EXPECT_TRUE(c.zones.empty());
    EXPECT_FALSE(store.Save({}));  // would otherwise wipe settings that are fine
    LoadedConfig again = ConfigStore(path).Load();
    ASSERT_EQ(again.status, LoadedConfig::Loaded);
    ASSERT_EQ(again.zones.size(), 1u);
    EXPECT_EQ(again.zones[0].name, L"Keep");
    EXPECT_TRUE(ConfigStore(path).Save({}));
}
TEST(Screen, LayoutListsEveryMonitor) {
    std::vector<int> a = ScreenLayout();
    ASSERT_GE(a.size(), 9u);
    EXPECT_EQ(a.size() % 9, 0u);
    EXPECT_EQ(a, ScreenLayout());
}
TEST_F(StoreTest, FileWithAnUnreadableZoneIsBackedUp) {
    WriteRaw("[Zones]\r\nVersion=2\r\nCount=2\r\n[Zone0]\r\nName=Good\r\nLeft=0\r\nTop=0\r\nRight=200\r\nBottom=200\r\n"
             "[Zone1]\r\nName=Bad\r\nLeft=x\r\nTop=0\r\nRight=200\r\nBottom=200\r\n");
    LoadedConfig c = ConfigStore(path).Load();
    ASSERT_EQ(c.status, LoadedConfig::Loaded);
    EXPECT_EQ(c.zones.size(), 1u);
    EXPECT_EQ(c.skipped, 1);
    EXPECT_EQ(c.backup, path + L".corrupt.bak");
    EXPECT_NE(GetFileAttributesW(c.backup.c_str()), INVALID_FILE_ATTRIBUTES);
}
TEST_F(StoreTest, SaveFailureIsReported) {
    EXPECT_FALSE(ConfigStore(dir + L"\\no\\such\\dir\\config.ini").Save({}));
}
TEST(Screen, OffScreenZoneComesBack) {
    Box v = VirtualScreen(), b{v.right + 5000, v.bottom + 5000, v.right + 5200, v.bottom + 5100}, r = BringOnScreen(b);
    EXPECT_TRUE(v.Contains(r));
    EXPECT_EQ(r.Width(), 200);
    Box w = PrimaryWorkArea(), inside{w.left + 5, w.top + 5, w.left + 100, w.top + 100};
    EXPECT_EQ(BringOnScreen(inside), inside);
}
TEST(Screen, WorkAreaAndContentRect) {
    Box w = PrimaryWorkArea();
    EXPECT_GT(w.Width(), 0);
    Box inside{w.left + 10, w.top + 10, w.left + 400, w.top + 300};
    EXPECT_EQ(WorkAreaOf(inside), w);
    Box c = ContentRect(inside);
    EXPECT_TRUE(inside.Contains(c));
    EXPECT_EQ(c.top - inside.top, TitleHeight(DpiAt(inside)));  // the title strip is kept free of icons
    EXPECT_LT(c.right, inside.right);
    EXPECT_EQ(Scale(32, 96), 32);
    EXPECT_EQ(Scale(32, 144), 48);
    EXPECT_EQ(TitleHeight(192), 64);
    EXPECT_GE(DpiAt(w), 96);
}
TEST(Screen, ScreenInfoForSorting) {
    ScreenInfo s = MakeScreenInfo();
    Box w = PrimaryWorkArea(), z{w.left + 10, w.top + 10, w.left + 400, w.top + 300};
    EXPECT_EQ(s.contentRect(z), ContentRect(z));
    EXPECT_EQ(s.workArea(z), w);
    EXPECT_TRUE(s.nameLess(L"file2.pdf", L"File10.pdf"));   // the order Explorer shows
    EXPECT_FALSE(s.nameLess(L"File10.pdf", L"file2.pdf"));
    EXPECT_FALSE(s.nameLess(L"same", L"SAME"));
    (void)SystemUsesTraditionalChinese();                   // must not crash on any locale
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
