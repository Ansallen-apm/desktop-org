// End-to-end check against a real Explorer desktop. It creates desktop files, replaces the settings file
// and controls the mouse, so it only runs when DESKTOPORG_CI=1.
//   desktop_check <DesktopOrg.exe> <output directory>
#include "app_logic.h"
#include "backdrop.h"
#include "desktop_view.h"
#include "commands.h"
#include "config_store.h"
#include "resource.h"
#include "rules.h"
#include "screen.h"
#include <shellapi.h>
#include <algorithm>
#include <climits>
#include <cstdio>
#include <string>
#include <cstring>
#include <functional>

static int g_failed = 0;
static std::wstring g_out;

static void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++g_failed;
}

static void Pump(int ms) {
    DWORD end = GetTickCount() + ms;
    do {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        Sleep(20);
    } while (GetTickCount() < end);
}
static bool WaitFor(const std::function<bool()>& f, int ms = 15000) {
    for (DWORD start = GetTickCount(); GetTickCount() - start < DWORD(ms); Pump(100)) if (f()) return true;
    return false;
}

static void Screenshot(const wchar_t* name) {
    Box v = VirtualScreen();
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), v.Width(), v.Height(), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, bmp);
    BitBlt(dc, 0, 0, v.Width(), v.Height(), screen, v.left, v.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    DWORD size = DWORD(v.Width()) * v.Height() * 4, n = 0;
    BITMAPFILEHEADER fh{0x4D42, DWORD(sizeof(fh) + sizeof(BITMAPINFOHEADER)) + size, 0, 0, sizeof(fh) + sizeof(BITMAPINFOHEADER)};
    HANDLE f = CreateFileW((g_out + L"\\" + name + L".bmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    WriteFile(f, &fh, sizeof(fh), &n, nullptr);
    WriteFile(f, &bi.bmiHeader, sizeof(BITMAPINFOHEADER), &n, nullptr);
    WriteFile(f, bits, size, &n, nullptr);
    CloseHandle(f);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

static bool Read(DesktopSnapshot& d) { DesktopView v; return v.Connect() && v.Read(d); }
static IconPositions Positions() {
    DesktopSnapshot d;
    IconPositions r;
    if (Read(d)) for (auto& i : d.icons) r[i.id] = i.pos;
    return r;
}
static bool Near(Pt a, Pt b, int tol = 2) { return std::abs(a.x - b.x) <= tol && std::abs(a.y - b.y) <= tol; }
static bool Same(const IconPositions& a, const IconPositions& b) {
    if (a.empty() || a.size() != b.size()) return false;
    for (auto& e : a) { auto it = b.find(e.first); if (it == b.end() || !Near(e.second, it->second)) return false; }
    return true;
}

static std::vector<HWND> ZoneWindows() {
    std::vector<HWND> r;
    auto collect = [](HWND h, LPARAM lp) -> BOOL {
        wchar_t c[64];
        GetClassNameW(h, c, 64);
        if (!lstrcmpW(c, L"DesktopOrgZone")) reinterpret_cast<std::vector<HWND>*>(lp)->push_back(h);
        return TRUE;
    };
    struct Ctx { std::vector<HWND>* r; WNDENUMPROC f; } ctx{&r, collect};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<Ctx*>(lp);
        c->f(h, reinterpret_cast<LPARAM>(c->r));
        EnumChildWindows(h, c->f, reinterpret_cast<LPARAM>(c->r));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return r;
}

static void Mouse(DWORD flags, int x, int y) {
    Box v = VirtualScreen();
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi.dx = LONG((x - v.left) * 65536LL / v.Width() + 1);
    i.mi.dy = LONG((y - v.top) * 65536LL / v.Height() + 1);
    i.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE | flags;
    SendInput(1, &i, sizeof(i));
    Pump(60);
}
static void Drag(Pt a, Pt b) {
    Mouse(0, a.x, a.y);
    Mouse(MOUSEEVENTF_LEFTDOWN, a.x, a.y);
    Mouse(0, (a.x + b.x) / 2, (a.y + b.y) / 2);
    Mouse(0, b.x, b.y);
    Mouse(MOUSEEVENTF_LEFTUP, b.x, b.y);
}
static void Key(WORD vk) {
    INPUT i[2]{};
    i[0].type = i[1].type = INPUT_KEYBOARD;
    i[0].ki.wVk = i[1].ki.wVk = vk;
    i[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, i, sizeof(INPUT));
    Pump(300);
}
static HWND WaitDialog(int id) {  // a DesktopOrg dialog containing the given control
    HWND found = nullptr;
    WaitFor([&] {
        for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"#32770", nullptr)) != nullptr;)
            if (IsWindowVisible(h) && GetDlgItem(h, id) && GetDlgItem(h, IDC_TEXT)) { found = h; return true; }
        return false;
    }, 5000);
    return found;
}
// SetDlgItemText cannot change controls of another process.
static void SetText(HWND dlg, const wchar_t* s) { SendDlgItemMessageW(dlg, IDC_TEXT, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(s)); }

static std::vector<COLORREF> Pixels(const Box& b) {
    HDC dc = GetDC(nullptr);
    std::vector<COLORREF> v;
    for (int y = b.top; y < b.bottom; ++y) for (int x = b.left; x < b.right; ++x) v.push_back(GetPixel(dc, x, y));
    ReleaseDC(nullptr, dc);
    return v;
}
static int Diff(COLORREF a, COLORREF b) {
    return std::max({std::abs(GetRValue(a) - GetRValue(b)), std::abs(GetGValue(a) - GetGValue(b)), std::abs(GetBValue(a) - GetBValue(b))});
}

static HWND EditWindow() { return FindWindowW(L"DesktopOrgEdit", nullptr); }
static bool OpenEdit(HWND app) {
    PostMessageW(app, WM_COMMAND, CmdEdit, 0);
    bool ok = WaitFor([] { return EditWindow() && IsWindowVisible(EditWindow()); });
    Pump(500);
    return ok;
}

static void Chord(WORD vk) {  // Ctrl+Shift+key
    const WORD keys[] = {VK_CONTROL, VK_SHIFT, vk};
    INPUT in[6]{};
    for (int k = 0; k < 6; ++k) {
        in[k].type = INPUT_KEYBOARD;
        in[k].ki.wVk = keys[k < 3 ? k : 5 - k];
        if (k >= 3) in[k].ki.dwFlags = KEYEVENTF_KEYUP;
    }
    SendInput(6, in, sizeof(INPUT));
    Pump(300);
}
static void Click(Pt p, bool right = false, int times = 1) {
    Mouse(0, p.x, p.y);
    for (int k = 0; k < times; ++k) {
        Mouse(right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN, p.x, p.y);
        Mouse(right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP, p.x, p.y);
    }
}
static HWND VisibleWindow(const wchar_t* cls, const wchar_t* title) {
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, cls, title)) != nullptr;) if (IsWindowVisible(h)) return h;
    return nullptr;
}
static HWND WaitBox() {  // a DesktopOrg message box
    HWND h = nullptr;
    WaitFor([&] { return (h = VisibleWindow(L"#32770", L"DesktopOrg")) != nullptr; }, 8000);
    Pump(300);
    return h;
}
static HWND WaitMenu() {
    HWND h = nullptr;
    WaitFor([&] { return (h = VisibleWindow(L"#32768", nullptr)) != nullptr; }, 5000);
    Pump(300);
    return h;
}
static bool Answer(HWND box, int id) {
    if (!box) return false;
    // A message box with OK alone gives that button the id IDCANCEL, so press whichever button is there.
    HWND button = GetDlgItem(box, id);
    if (!button && id == IDOK) button = GetDlgItem(box, IDCANCEL);
    if (!button) return false;
    PostMessageW(box, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(button), BN_CLICKED), reinterpret_cast<LPARAM>(button));
    return WaitFor([&] { return !IsWindow(box); }, 5000);
}
static Pt Center(const Box& b) { return {(b.left + b.right) / 2, (b.top + b.bottom) / 2}; }

// After a sort: enough icons lie fully inside their zone's content area, none overlap, and sorting again moves nothing.
// Icons that did not fit stay where they were, which may be anywhere.
template <class F>
static void CheckSorted(const std::vector<Zone>& zones, const char* what, int atLeast, F sortAgain) {
    DesktopSnapshot d;
    Read(d);
    int inside = 0, overlaps = 0;
    for (size_t a = 0; a < d.icons.size(); ++a) {
        const IconInfo& icon = d.icons[a];
        int t = icon.name.rfind(L"dorg ", 0) == 0 ? FindTargetZone(zones, icon.kind, icon.name) : -1;
        if (t >= 0 && ContentRect(zones[t].rect).Contains(OccupiedArea(d.grid, icon.pos))) ++inside;
        for (size_t b = a + 1; b < d.icons.size(); ++b)
            if (OccupiedArea(d.grid, icon.pos).Intersects(OccupiedArea(d.grid, d.icons[b].pos))) {
                ++overlaps;
                std::printf("      overlap: %ls %d,%d and %ls %d,%d\n", icon.name.c_str(), icon.pos.x, icon.pos.y,
                            d.icons[b].name.c_str(), d.icons[b].pos.x, d.icons[b].pos.y);
            }
    }
    IconPositions before = Positions();
    sortAgain();
    Read(d);
    int moved = 0;
    for (const IconInfo& i : d.icons) {
        auto it = before.find(i.id);
        if (it != before.end() && !Near(it->second, i.pos)) ++moved;
    }
    std::printf("      cell %dx%d offset %d snap %d: %d inside, %d overlaps, %d moved by a second sort\n", d.grid.cellW, d.grid.cellH,
                d.grid.iconOffset.x, d.grid.snap, inside, overlaps, moved);
    Check(inside >= atLeast && overlaps == 0 && moved == 0, what);
}
// A corner of the zone's body with no icon on it, for comparing pixels.
static Box FreeSpot(const Box& z) {
    DesktopSnapshot d;
    Read(d);
    const Box c = ContentRect(z);
    const Box spots[] = {{c.left + 8, c.bottom - 24, c.left + 24, c.bottom - 8}, {c.right - 24, c.bottom - 24, c.right - 8, c.bottom - 8},
                         {c.left + 8, c.top + 8, c.left + 24, c.top + 24}, {c.right - 24, c.top + 8, c.right - 8, c.top + 24}};
    for (const Box& s : spots) {
        bool free = true;
        for (const IconInfo& i : d.icons) free &= !IconCell(d.grid, i.pos).Intersects(s);
        if (free) return s;
    }
    return spots[0];
}
static void WriteFileRaw(const std::wstring& path, const char* text) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    WriteFile(f, text, DWORD(strlen(text)), &n, nullptr);
    CloseHandle(f);
}

static void CheckZonesShown(size_t count, const char* what) {
    WaitFor([&] { return ZoneWindows().size() == count; });
    auto w = ZoneWindows();
    Check(w.size() == count, what);
    if (w.empty()) return;
    HWND parent = GetAncestor(w[0], GA_PARENT), progman = FindWindowW(L"Progman", nullptr);
    wchar_t c[64] = L"";
    GetClassNameW(parent, c, 64);
    std::printf("      zone parent: %ls\n", c);
    Check(parent == progman || !lstrcmpW(c, L"WorkerW"), "zones live inside the desktop");
    if (HWND view = FindWindowExW(parent, nullptr, L"SHELLDLL_DefView", nullptr)) {
        bool below = false;
        for (HWND h = view; h; h = GetWindow(h, GW_HWNDNEXT)) below |= h == w[0];
        Check(below, "zones are below the icon layer");
    } else {
        Check(FindWindowExW(w[0], nullptr, L"SHELLDLL_DefView", nullptr) == nullptr, "zones are in the wallpaper layer");
    }
}

int Run(int argc, wchar_t** argv) {
    if (argc < 3 || GetEnvironmentVariableW(L"DESKTOPORG_CI", nullptr, 0) == 0) {
        std::puts("Refusing to run: this test rearranges the desktop. Set DESKTOPORG_CI=1 on a disposable machine.");
        return 2;
    }
    g_out = argv[2];
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    PWSTR p = nullptr;
    SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p);
    const std::wstring desk = std::wstring(p) + L"\\";
    CoTaskMemFree(p);
    const wchar_t* files[] = {L"dorg b10.pdf", L"dorg b2.pdf", L"dorg A.PDF", L"dorg \x5831\x50F9.jpg", L"dorg \x03B1\x05D0.jpg",
                              L"dorg site.url", L"dorg note.txt", L"dorg o1.log", L"dorg o2.log"};
    for (auto f : files) CloseHandle(CreateFileW((desk + f).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
    CreateDirectoryW((desk + L"dorg folder").c_str(), nullptr);
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, desk.c_str(), nullptr);

    DesktopSnapshot d;
    bool seen = WaitFor([&] { if (!Read(d)) return false; int n = 0; for (auto& i : d.icons) n += i.name.rfind(L"dorg ", 0) == 0; return n == 10; }, 30000);
    Check(seen, "all new desktop icons are read with real file names (extensions hidden)");
    std::printf("      icons %d, cell %dx%d, offset %d,%d, snap %d, auto arrange %d, dpi %d\n", int(d.icons.size()), d.grid.cellW, d.grid.cellH,
                d.grid.iconOffset.x, d.grid.iconOffset.y, d.grid.snap, d.autoArrange, DpiAt(PrimaryWorkArea()));
    if (d.autoArrange) { DesktopView v; Check(v.Connect() && v.SetAutoArrange(false), "auto arrange can be turned off"); }

    // Zones on the right half; the .log zone has room for one icon only.
    Box w = PrimaryWorkArea();
    int cw = d.grid.cellW, ch = d.grid.cellH, x = w.right - 7 * cw;
    auto zone = [&](int l, int t, int width, int height, const wchar_t* name, COLORREF color, const wchar_t* rules) {
        Zone z; z.rect = {l, t, l + width, t + height}; z.name = name; z.color = color; z.rules = ParseRules(rules); return z;
    };
    std::vector<Zone> zones{
        zone(x, w.top + 100, 3 * cw, 3 * ch + 36, L"\x6587\x4EF6", RGB(50, 100, 150), L".pdf"),
        zone(x + 3 * cw + 20, w.top + 100, 3 * cw, 3 * ch + 36, L"\x5A92\x9AD4", RGB(150, 100, 50), L".jpg"),
        zone(x, w.top + 156 + 3 * ch, 3 * cw, 2 * ch + 60, L"Folders & links", RGB(70, 140, 90), L"<folder>,<shortcut>"),
        zone(x + 3 * cw + 20, w.top + 156 + 3 * ch, 2 * cw + 8, 2 * ch + 36, L"Log", RGB(130, 90, 150), L".log")};
    zones[3].rect.right = zones[3].rect.left + (d.grid.snap ? 2 * cw + 7 : cw + 8);
    zones[3].rect.bottom = zones[3].rect.top + (d.grid.snap ? 2 * ch + 35 : ch + 36);
    ConfigStore store(ConfigStore::DefaultPath());
    Check(store.Save(zones), "settings written");

    IconPositions start = Positions();
    ShellExecuteW(nullptr, L"open", argv[1], nullptr, nullptr, SW_SHOWNORMAL);
    HWND app = nullptr;
    Check(WaitFor([&] { return (app = FindWindowW(kMainClass, nullptr)) != nullptr; }), "program starts");
    if (!app) return 1;
    CheckZonesShown(4, "four zones shown");
    Pump(1500);
    Check(Same(start, Positions()), "starting the program moves no icon");
    Screenshot(L"1-started");

    ShellExecuteW(nullptr, L"open", argv[1], nullptr, nullptr, SW_SHOWNORMAL);
    Pump(1500);
    HWND first = FindWindowExW(nullptr, nullptr, kMainClass, nullptr);
    Check(first == app && !FindWindowExW(nullptr, first, kMainClass, nullptr), "second start does not open a second copy");

    auto sort = [&] { PostMessageW(app, WM_COMMAND, CmdSort, 0); Pump(3000); };
    sort();
    Screenshot(L"2-sorted");
    Read(d);
    auto shown = BringOnScreen(zones);
    int inside = 0, logs = 0;
    std::map<std::wstring, Pt> at;
    for (auto& i : d.icons) {
        if (i.name.rfind(L"dorg ", 0) != 0) continue;
        at[i.name] = i.pos;
        int t = FindTargetZone(shown, i.kind, i.name);
        bool in = t >= 0 && shown[t].rect.Contains(OccupiedArea(d.grid, i.pos));
        std::printf("      %-9s zone %d  at %d,%d\n", in ? "inside" : "outside", t, i.pos.x, i.pos.y);
        if (t == 3) logs += in; else if (t >= 0) inside += in;
    }
    Check(inside == 7, "pdf, jpg, folder and shortcut icons are inside their zones");
    Check(logs == 1, "log zone takes the one icon that fits");
    Check(Near(at[L"dorg note.txt"], start[desk + L"dorg note.txt"]), "unmatched icon did not move");
    Pt a = at[L"dorg A.PDF"], b2 = at[L"dorg b2.pdf"], b10 = at[L"dorg b10.pdf"];
    auto order = [](Pt q, Pt r) { return q.y < r.y - 5 || (std::abs(q.y - r.y) <= 5 && q.x < r.x); };
    Check(order(a, b2) && order(b2, b10), "natural name order: A, b2, b10");

    // What is on screen: compare the desktop with zones shown and hidden.
    {
        const Zone& z = shown[2];
        Box empty{z.rect.left + 8, z.rect.bottom - 24, z.rect.left + 24, z.rect.bottom - 8};
        Pt ip = at[L"dorg folder"];
        Box icon{ip.x, ip.y, ip.x + 48, ip.y + 48};
        auto bgOn = Pixels(empty), icOn = Pixels(icon);
        PostMessageW(app, WM_COMMAND, CmdToggle, 0);
        Pump(1500);
        auto bgOff = Pixels(empty), icOff = Pixels(icon);
        PostMessageW(app, WM_COMMAND, CmdToggle, 0);
        Pump(1500);
        auto mix = [](int c, int back) { return (c * 110 + back * 145) / 255; };
        int blended = 0, kept = 0;
        for (size_t i = 0; i < bgOn.size(); ++i)
            blended += Diff(bgOn[i], RGB(mix(GetRValue(z.color), GetRValue(bgOff[i])), mix(GetGValue(z.color), GetGValue(bgOff[i])),
                                         mix(GetBValue(z.color), GetBValue(bgOff[i])))) <= 4;
        for (size_t i = 0; i < icOn.size(); ++i) kept += Diff(icOn[i], icOff[i]) <= 2;
        std::printf("      zone %06lx, wallpaper %06lx, blended %d/%d; icon pixels unchanged %d/%d\n", bgOn[0], bgOff[0], blended, int(bgOn.size()), kept, int(icOn.size()));
        Check(blended == int(bgOn.size()), "zone is translucent over the wallpaper");
        Check(kept > int(icOn.size()) / 10 && kept < int(icOn.size()), "icon is drawn on top of the zone");
    }

    IconPositions sorted = Positions();
    sort();
    Check(Same(sorted, Positions()), "sorting twice changes nothing");
    PostMessageW(app, WM_COMMAND, CmdUndo, 0);
    Pump(3000);
    // The second sort moved nothing, so undo still returns to the state before the first.
    Check(Same(start, Positions()), "undo restores every icon");

    // Auto arrange: sorting must ask first, then turn it off.
    {
        DesktopView v;
        v.Connect();
        Check(v.SetAutoArrange(true), "auto arrange switched on for the test");
        Pump(1000);
        IconPositions arranged = Positions();
        PostMessageW(app, WM_COMMAND, CmdSort, 0);
        HWND box = nullptr;
        Check(WaitFor([&] { box = FindWindowW(L"#32770", L"DesktopOrg"); return box && IsWindowVisible(box); }, 5000), "sorting asks about auto arrange");
        if (box) PostMessageW(box, WM_COMMAND, IDNO, 0);
        Pump(1500);
        Check(Same(arranged, Positions()), "answering No changes nothing");
        PostMessageW(app, WM_COMMAND, CmdSort, 0);
        WaitFor([&] { box = FindWindowW(L"#32770", L"DesktopOrg"); return box && IsWindowVisible(box); }, 5000);
        if (box) PostMessageW(box, WM_COMMAND, IDYES, 0);
        Pump(3000);
        Read(d);
        Check(!d.autoArrange, "answering Yes turns auto arrange off");
        IconPositions again = Positions();
        bool same = true;
        for (const wchar_t* f : {L"dorg A.PDF", L"dorg b2.pdf", L"dorg b10.pdf", L"dorg folder"}) same &= Near(again[desk + f], sorted[desk + f]);
        Check(same, "and sorts to the same places");
    }
    sorted = Positions();

    // ── edit mode ──
    Pt grab{zones[0].rect.left + 2 * cw, zones[0].rect.top + 12};
    Check(OpenEdit(app), "edit mode opens");
    Screenshot(L"3-edit");
    Drag(grab, {grab.x - 2 * cw - 20, grab.y + ch + 30});
    Screenshot(L"3-edit-dragged");
    Key(VK_ESCAPE);
    Check(WaitFor([] { return !EditWindow(); }, 3000), "Esc leaves edit mode");
    Pump(1500);
    Check(Same(sorted, Positions()) && store.Load().zones[0].rect == zones[0].rect, "Esc discards all changes");

    Check(OpenEdit(app), "edit mode opens again");
    Drag(grab, {grab.x - 2 * cw - 20, grab.y + ch + 30});
    Pt c1{w.left + 2 * cw - 10, w.top + 4 * ch}, c2{c1.x + 2 * cw, c1.y + ch * 26 / 10};
    Drag(c1, c2);
    HWND name = WaitDialog(IDC_PROMPT);
    Check(name != nullptr, "drawing a zone asks for its name");
    if (name) {
        SetText(name, L"\x65B0\x5340");
        PostMessageW(name, WM_COMMAND, IDOK, 0);
        WaitFor([&] { return !IsWindow(name); }, 3000);
        HWND rules = WaitDialog(IDC_FOLDER);
        Check(rules != nullptr, "then for its rules");
        if (rules) {
            Screenshot(L"4-rules");
            SetText(rules, L"TXT, .md");
            PostMessageW(rules, WM_COMMAND, IDOK, 0);
            WaitFor([&] { return !IsWindow(rules); }, 3000);
        }
    }
    Pump(300);
    SetForegroundWindow(EditWindow());
    Key(VK_RETURN);
    Check(WaitFor([] { return !EditWindow(); }, 3000), "Enter applies");
    Pump(3000);
    LoadedConfig saved = store.Load();
    Check(saved.zones.size() == 5 && saved.zones[4].name == L"\x65B0\x5340" &&
          saved.zones[4].rules == std::vector<std::wstring>{L".txt", L".md"}, "new zone is saved with its rules");
    Pt moved{saved.zones[0].rect.left - zones[0].rect.left, saved.zones[0].rect.top - zones[0].rect.top};
    std::printf("      moved %d,%d; zones %d; last has %d rules\n", moved.x, moved.y, int(saved.zones.size()), int(saved.zones.back().rules.size()));
    // With "align to grid" on, a zone holding icons moves by whole cells.
    Check(Near(moved, d.grid.snap ? Pt{-2 * cw, ch} : Pt{-2 * cw - 20, ch + 30}, 3), "zone moved by the dragged distance, snapped to the icon grid");
    IconPositions after = Positions();
    bool followed = true;
    for (const wchar_t* f : {L"dorg A.PDF", L"dorg b2.pdf", L"dorg b10.pdf"}) {
        Pt o = sorted[desk + f], n = after[desk + f];
        followed &= Near({n.x - o.x, n.y - o.y}, moved, 3);
    }
    Check(followed, "icons moved with their zone");
    CheckZonesShown(5, "five zones shown after editing");
    Screenshot(L"5-edited");

    PostMessageW(app, WM_COMMAND, CmdToggle, 0);
    Check(WaitFor([] { return ZoneWindows().empty(); }, 5000), "zones can be hidden");
    PostMessageW(app, WM_COMMAND, CmdToggle, 0);
    CheckZonesShown(5, "and shown again");

    // ── Explorer restart ──
    auto restartExplorer = [] {
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        DWORD pid = 0;
        GetWindowThreadProcessId(tray, &pid);
        HANDLE proc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        TerminateProcess(proc, 1);
        WaitForSingleObject(proc, 5000);
        CloseHandle(proc);
        Pump(3000);
        if (!FindWindowW(L"Shell_TrayWnd", nullptr)) ShellExecuteW(nullptr, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);
        Check(WaitFor([] { return FindWindowW(L"Shell_TrayWnd", nullptr) != nullptr; }, 30000), "Explorer is back");
        Pump(5000);
    };
    restartExplorer();
    Check(IsWindow(app) != FALSE, "program survives an Explorer restart");
    CheckZonesShown(5, "zones return after an Explorer restart");
    WaitFor([] { return Positions().size() >= 10; }, 20000);
    sort();
    Screenshot(L"6-after-explorer-restart");
    Read(d);
    bool note = false;
    for (auto& i : d.icons) if (i.name == L"dorg note.txt") note = saved.zones[4].rect.Contains(OccupiedArea(d.grid, i.pos));
    Check(note, "sorting works after the restart, using the new rule");

    // ── hotkeys and the tray icon's messages ──
    Chord('D');
    Check(WaitFor([] { return ZoneWindows().empty(); }, 5000), "Ctrl+Shift+D hides the zones");
    Chord('D');
    Check(WaitFor([] { return ZoneWindows().size() == 5; }, 5000), "and shows them again");
    Chord('E');
    Check(WaitFor([] { return EditWindow() && IsWindowVisible(EditWindow()); }, 5000), "Ctrl+Shift+E opens edit mode");
    Pump(500);
    SetForegroundWindow(EditWindow());
    Key(VK_ESCAPE);
    Check(WaitFor([] { return !EditWindow(); }, 3000), "and Esc closes it");
    WaitFor([] { return ZoneWindows().size() == 5; }, 5000);
    const UINT kTrayMessage = WM_APP + 1;
    PostMessageW(app, kTrayMessage, 0, WM_LBUTTONDBLCLK);
    Check(WaitFor([] { return ZoneWindows().empty(); }, 5000), "double-clicking the tray icon hides the zones");
    PostMessageW(app, kTrayMessage, 0, WM_LBUTTONDBLCLK);
    Check(WaitFor([] { return ZoneWindows().size() == 5; }, 5000), "and shows them again");
    Mouse(0, w.left + w.Width() / 3, w.top + w.Height() / 2);
    PostMessageW(app, kTrayMessage, 0, WM_RBUTTONUP);
    HWND trayMenu = WaitMenu();
    Check(trayMenu != nullptr, "right-clicking the tray icon opens the menu");
    Screenshot(L"8-tray-menu");
    PostMessageW(app, WM_CANCELMODE, 0, 0);
    Check(WaitFor([] { return !VisibleWindow(L"#32768", nullptr); }, 5000), "and the menu closes");

    // ── other desktop view settings ──
    {
        const std::vector<Zone> now = BringOnScreen(store.Load().zones);
        DesktopView v;
        Check(v.Connect() && v.View(), "desktop view available");
        if (v.View()) {
            const struct { int size; const char* what; } sizes[] = {{32, "small icons sort correctly"}, {96, "large icons sort correctly"},
                                                                    {48, "medium icons sort correctly"}};
            for (const auto& s : sizes) {
                v.View()->SetViewModeAndIconSize(FVM_ICON, s.size);
                Pump(2500);
                sort();
                CheckSorted(now, s.what, 2, sort);
            }
            Screenshot(L"9-medium-again");
            v.View()->SetCurrentFolderFlags(FWF_SNAPTOGRID, 0);
            Pump(1500);
            sort();
            CheckSorted(now, "sorting works with align-to-grid off", 6, sort);
            Read(d);
            Check(!d.grid.snap, "align-to-grid is really off");
            Pt first{-1, -1};
            for (auto& i : d.icons) if (i.name == L"dorg A.PDF") first = i.pos;
            Box cell = IconCell(d.grid, first), content = ContentRect(now[0].rect);
            Check(Near({cell.left, cell.top}, {content.left, content.top}), "icons then start at the zone's corner");
            v.View()->SetCurrentFolderFlags(FWF_SNAPTOGRID, FWF_SNAPTOGRID);
            Pump(1500);
            sort();
            CheckSorted(now, "and with align-to-grid back on", 6, sort);
        }
    }

    PostMessageW(app, WM_COMMAND, CmdExit, 0);
    Check(WaitFor([] { return !FindWindowW(kMainClass, nullptr) && ZoneWindows().empty(); }), "exit removes everything");
    // ── second run in Traditional Chinese: damaged settings, rule conflicts, failed save, no zones ──
    SetEnvironmentVariableW(L"DESKTOPORG_LANG", L"zh-TW");
    Pump(2000);  // the window is gone a moment before the process, which still counts as "already running"
    auto launch = [&]() -> HWND {
        ShellExecuteW(nullptr, L"open", argv[1], nullptr, nullptr, SW_SHOWNORMAL);
        HWND h = nullptr;
        WaitFor([&] { return (h = FindWindowW(kMainClass, nullptr)) != nullptr; });
        return h;
    };
    auto quit = [&](HWND h) {
        PostMessageW(h, WM_COMMAND, CmdExit, 0);
        bool gone = WaitFor([] { return !FindWindowW(kMainClass, nullptr) && ZoneWindows().empty(); });
        Pump(2000);
        return gone;
    };
    {
        DeleteFileW((store.Path() + L".corrupt.bak").c_str());
        WriteFileRaw(store.Path(), "this is not a settings file");
        ShellExecuteW(nullptr, L"open", argv[1], nullptr, nullptr, SW_SHOWNORMAL);
        HWND box = WaitBox();
        Check(box != nullptr, "damaged settings are reported");
        Screenshot(L"zh-1-damaged-settings");
        Answer(box, IDOK);
        HWND app2 = nullptr;
        WaitFor([&] { return (app2 = FindWindowW(kMainClass, nullptr)) != nullptr; });
        Check(WaitFor([] { return ZoneWindows().size() == 2; }), "and the default zones are shown instead");
        Check(GetFileAttributesW((store.Path() + L".corrupt.bak").c_str()) != INVALID_FILE_ATTRIBUTES, "the damaged file is kept as a backup");
        Pump(1000);
        Screenshot(L"zh-2-default-zones");
        const std::vector<Zone> def = MakeDefaultZones(PrimaryWorkArea(), DpiAt(PrimaryWorkArea()));

        Mouse(0, w.left + w.Width() / 3, w.top + w.Height() / 2);
        PostMessageW(app2, WM_APP + 1, 0, WM_RBUTTONUP);
        Check(WaitMenu() != nullptr, "tray menu opens");
        Screenshot(L"zh-3-tray-menu");
        PostMessageW(app2, WM_CANCELMODE, 0, 0);
        WaitFor([] { return !VisibleWindow(L"#32768", nullptr); }, 5000);

        // rules: invalid input, then taking a rule from the other zone
        Check(OpenEdit(app2), "edit mode opens");
        Screenshot(L"zh-4-edit");
        Click(Center(def[1].rect), false, 2);
        HWND rules = WaitDialog(IDC_FOLDER);
        Check(rules != nullptr, "double-clicking a zone opens its rules");
        if (rules) {
            Screenshot(L"zh-5-rules");
            SetText(rules, L".jpg, .pdf, a/b");
            PostMessageW(rules, WM_COMMAND, IDOK, 0);
            box = WaitBox();
            Check(box != nullptr, "an invalid extension is reported");
            Screenshot(L"zh-6-invalid-rule");
            Answer(box, IDOK);
            Check(IsWindow(rules) != FALSE, "and the rules dialog stays open");
            SetText(rules, L".jpg, .pdf");
            PostMessageW(rules, WM_COMMAND, IDOK, 0);
            box = WaitBox();
            Check(box != nullptr, "taking a rule from another zone asks first");
            Screenshot(L"zh-7-rule-conflict");
            Answer(box, IDYES);
            WaitFor([&] { return !IsWindow(rules); }, 3000);
        }
        Pump(300);
        Click(Center(def[0].rect), true);
        HWND menu = WaitMenu();
        Check(menu != nullptr, "right-clicking a zone opens its menu");
        Screenshot(L"zh-8-zone-menu");
        PostMessageW(EditWindow(), WM_CANCELMODE, 0, 0);
        WaitFor([] { return !VisibleWindow(L"#32768", nullptr); }, 5000);
        SetForegroundWindow(EditWindow());
        Key(VK_RETURN);
        Check(WaitFor([] { return !EditWindow(); }, 3000), "Enter applies");
        Pump(1500);
        LoadedConfig c = store.Load();
        auto has = [](const Zone& z, const wchar_t* r) { return std::find(z.rules.begin(), z.rules.end(), r) != z.rules.end(); };
        Check(c.zones.size() == 2 && !has(c.zones[0], L".pdf") && has(c.zones[1], L".pdf") && has(c.zones[1], L".jpg") && has(c.zones[0], L".docx"),
              "the rule moved to the other zone and was saved");

        // a save that fails
        SetFileAttributesW(store.Path().c_str(), FILE_ATTRIBUTE_READONLY);
        Check(OpenEdit(app2), "edit mode opens");
        Pt n1{w.left + 3 * cw, w.top + 3 * ch}, n2{n1.x + 3 * cw, n1.y + 2 * ch};
        Drag(n1, n2);
        HWND name = WaitDialog(IDC_PROMPT);
        Check(name != nullptr, "name dialog");
        if (name) {
            Screenshot(L"zh-9-name");
            SetText(name, L"\x552F\x8B80\x6E2C\x8A66");
            PostMessageW(name, WM_COMMAND, IDOK, 0);
            WaitFor([&] { return !IsWindow(name); }, 3000);
            HWND r2 = WaitDialog(IDC_FOLDER);
            if (r2) { PostMessageW(r2, WM_COMMAND, IDCANCEL, 0); WaitFor([&] { return !IsWindow(r2); }, 3000); }
        }
        Pump(300);
        SetForegroundWindow(EditWindow());
        Key(VK_RETURN);
        box = WaitBox();
        Check(box != nullptr, "a failed save is reported");
        Screenshot(L"zh-10-save-failed");
        Answer(box, IDOK);
        Check(WaitFor([] { return ZoneWindows().size() == 3; }), "the change still applies until the program closes");
        SetFileAttributesW(store.Path().c_str(), FILE_ATTRIBUTE_NORMAL);
        Check(store.Load().zones.size() == 2, "and the settings file was left intact");
        Pump(500);
        Screenshot(L"zh-11-three-zones");

        // deleting every zone
        Check(OpenEdit(app2), "edit mode opens");
        for (const Box& z : {def[0].rect, def[1].rect, ZoneEditor::DragCreate(n1, n2)}) {
            Click(Center(z), true);
            menu = WaitMenu();
            if (!menu) { Check(false, "zone menu opens"); continue; }
            RECT mr;
            GetWindowRect(menu, &mr);
            Click({(mr.left + mr.right) / 2, mr.bottom - 14});  // last item: delete
            WaitFor([] { return !VisibleWindow(L"#32768", nullptr); }, 5000);
            Pump(300);
        }
        Screenshot(L"zh-12-all-deleted");
        SetForegroundWindow(EditWindow());
        Key(VK_RETURN);
        Check(WaitFor([] { return !EditWindow(); }, 3000), "Enter applies");
        Pump(1500);
        c = store.Load();
        Check(c.status == LoadedConfig::Loaded && c.zones.empty() && ZoneWindows().empty(), "all zones can be deleted");
        Check(quit(app2), "exit");
        app2 = launch();
        Pump(2500);
        Check(app2 && ZoneWindows().empty() && store.Load().zones.empty(), "and they stay deleted after a restart");
        if (app2) Check(quit(app2), "exit");
    }

    // ── display scaling: the same checks at 125% and 150% ──
    {
        const UINT kGetScale = 0x009E, kSetScale = 0x009F;  // SPI_GETLOGICALDPIOVERRIDE, SPI_SETLOGICALDPIOVERRIDE
        SetEnvironmentVariableW(L"DESKTOPORG_LANG", nullptr);
        int current = 0;
        SystemParametersInfoW(kGetScale, 0, &current, 0);
        std::vector<Zone> big{zone(w.left + 2 * cw, w.top + 10, w.Width() - 3 * cw, w.Height() / 2 - 20, L"Documents \x6587\x4EF6", RGB(40, 70, 110), L".pdf, .jpg, .txt"),
                              zone(w.left + 2 * cw, w.top + w.Height() / 2, w.Width() - 3 * cw, w.Height() / 2 - 10, L"Other", RGB(110, 80, 50), L".log, <folder>, <shortcut>")};
        store.Save(big);
        HWND app3 = launch();
        WaitFor([] { return ZoneWindows().size() == 2; });
        auto sort3 = [&] { PostMessageW(app3, WM_COMMAND, CmdSort, 0); Pump(3500); };
        // Each scaling twice: changed while Explorer runs, and with an Explorer started at that scaling (as after signing in).
        for (int round = 0; round < 4; ++round) {
            const int percent = round < 2 ? 125 : 150;
            const bool fresh = round % 2 == 1;
            const std::string tag = std::to_string(percent) + (fresh ? "% after restarting Explorer" : "% changed live");
            if (!fresh) {
                bool set = SystemParametersInfoW(kSetScale, UINT(-current + (percent == 125 ? 1 : 2)), nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
                Pump(8000);
                std::printf("      scaling %d%%: set %d, dpi %d\n", percent, int(set), DpiAt(PrimaryWorkArea()));
            } else {
                restartExplorer();
            }
            const int dpi = DpiAt(PrimaryWorkArea());
            if (dpi != MulDiv(96, percent, 100)) { std::printf("SKIP  scaling could not be changed on this machine\n"); break; }
            Check(WaitFor([] { return ZoneWindows().size() == 2; }, 20000), ("zones are shown at " + tag).c_str());
            // The body window starts where the title strip ends.
            int title = INT_MAX;
            for (HWND z : ZoneWindows()) {
                RECT r;
                GetWindowRect(z, &r);
                for (const Zone& g : BringOnScreen(big))
                    if (r.top > g.rect.top && r.top < g.rect.bottom) title = std::min(title, int(r.top - g.rect.top));
            }
            Check(title == TitleHeight(dpi), ("zone titles follow the scaling at " + tag).c_str());
            sort3();
            Read(d);
            // Explorer centres an icon in its cell, the first column starts at the edge of the work area,
            // and icons on the snap grid are whole cells apart.
            Box work = PrimaryWorkArea();
            int minX = INT_MAX, minY = INT_MAX, offGrid = 0;
            for (const IconInfo& i : d.icons) { minX = std::min(minX, i.pos.x - work.left); minY = std::min(minY, i.pos.y - work.top); }
            for (const IconInfo& i : d.icons) {
                int rx = (i.pos.x - work.left - minX) % d.grid.cellW, ry = (i.pos.y - work.top - minY) % d.grid.cellH;
                if (std::min(rx, d.grid.cellW - rx) > 3 || std::min(ry, d.grid.cellH - ry) > 3) ++offGrid;
            }
            std::printf("      first icon at %d,%d; assumed offset %d,%d; cell %dx%d; %d of %d icons off the grid; list window dpi %d\n",
                        minX % d.grid.cellW, minY % d.grid.cellH, d.grid.iconOffset.x, d.grid.iconOffset.y, d.grid.cellW, d.grid.cellH,
                        offGrid, int(d.icons.size()), int(GetDpiForWindow(DesktopView().Connect() ? FindWindowExW(FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr), nullptr, L"SysListView32", nullptr) : nullptr)));
            Check(std::abs(minX % d.grid.cellW - d.grid.iconOffset.x) <= 2 && std::abs(minY % d.grid.cellH - d.grid.iconOffset.y) <= 2 && offGrid == 0,
                  ("icon cells are located correctly at " + tag).c_str());
            CheckSorted(BringOnScreen(big), ("sorting is correct at " + tag).c_str(), 9, sort3);
            Screenshot((L"scale-" + std::to_wstring(percent) + (fresh ? L"-fresh" : L"-live")).c_str());
            if (round == 3 && OpenEdit(app3)) {
                Screenshot(L"scale-150-edit");
                SetForegroundWindow(EditWindow());
                Key(VK_ESCAPE);
                WaitFor([] { return !EditWindow(); }, 3000);
            }
        }
        SystemParametersInfoW(kSetScale, UINT(-current), nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        Pump(6000);
        Check(DpiAt(PrimaryWorkArea()) == 96, "scaling restored");
        if (app3) Check(quit(app3), "exit");
        Read(d);
    }

    // ── fallback placement, used when a future Windows changes the desktop layout ──
    {
        const Zone z = zones[1];
        Box spot = FreeSpot(z.rect);
        auto off = Pixels(spot);
        Backdrop b;
        Check(b.Show({z}, false) && b.UsesFallback() && b.IsAlive(), "fallback placement can be created");
        Pump(1500);
        Screenshot(L"7-fallback");
        auto on = Pixels(spot);
        int changed = 0, restored = 0;
        for (size_t i = 0; i < on.size(); ++i) changed += Diff(on[i], off[i]) > 4;
        Check(changed == int(on.size()), "fallback zones are visible on the desktop");
        wchar_t cls[64] = L"";
        GetClassNameW(WindowFromPoint(POINT{spot.left, spot.top}), cls, 64);
        Check(lstrcmpW(cls, L"DesktopOrgZone") != 0, "and let the mouse through");
        b.Clear();
        Pump(1000);
        auto gone = Pixels(spot);
        for (size_t i = 0; i < gone.size(); ++i) restored += Diff(gone[i], off[i]) <= 2;
        Check(restored == int(gone.size()), "and disappear again");
    }

    std::printf("\n%d failure(s)\n", g_failed);
    return g_failed ? 1 : 0;
}

int main() {
    int n = 0;
    wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
    return Run(n, a);
}
