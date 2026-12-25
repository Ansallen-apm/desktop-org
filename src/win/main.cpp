#include "app_logic.h"
#include "autostart.h"
#include "backdrop.h"
#include "commands.h"
#include "config_store.h"
#include "desktop_view.h"
#include "edit_window.h"
#include "resource.h"
#include "rules.h"
#include "screen.h"
#include "ui_text.h"
#include <shellapi.h>

namespace {

const UINT WM_TRAY = WM_APP + 1;
const UINT WM_ALREADY = WM_APP + 2;  // sent by a second instance
enum { TimerWatch = 1, TimerRefresh = 2, TimerTrim = 3 };
enum { HotkeyToggle = 1, HotkeyEdit = 2 };
#define WIDE2(x) L##x
#define WIDE(x) WIDE2(x)

class App {
public:
    int Run(HINSTANCE inst);

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void LoadConfig(std::vector<std::wstring>& warnings, std::vector<std::wstring>& notes);
    void AddTray();
    void Notify(const std::wstring& text, DWORD icon = NIIF_INFO);
    void Notify(const Summary& s);
    void OnEnvironmentChanged();
    void Warn(const std::wstring& text) { MessageBoxW(m_hwnd, text.c_str(), L"DesktopOrg", MB_ICONWARNING | MB_SETFOREGROUND); }
    void ShowMenu();
    void Execute(int cmd);
    void RefreshBackdrop();
    void Sort();
    void Undo();
    void Edit();
    void CopyDiagnostics();

    HWND m_hwnd = nullptr;
    UINT m_taskbarCreated = 0;
    ConfigStore m_store{ConfigStore::DefaultPath()};
    LoadedConfig::Status m_configStatus = LoadedConfig::Missing;
    std::vector<Zone> m_zones;  // positions as saved; use BringOnScreen(m_zones) for display
    Backdrop m_backdrop;
    IconPositions m_undo;
    bool m_visible = true, m_editing = false, m_busy = false, m_fallbackTold = false, m_menuOpen = false;
    int  m_fallbackChecks = 0, m_afterMenu = 0;
    DesktopView m_desktop;
    std::vector<int> m_shownLayout;  // screen layout the zones were last drawn for
    std::wstring m_unshown;          // a notification the tray was not ready for
    DWORD        m_unshownIcon = 0;
};

int App::Run(HINSTANCE inst) {
    m_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.lpszClassName = kMainClass;
    // A hidden top-level window: message-only windows do not receive TaskbarCreated.
    if (!RegisterClassW(&wc) ||
        !CreateWindowExW(WS_EX_TOOLWINDOW, kMainClass, L"DesktopOrg", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, this)) {
        MessageBoxW(nullptr, T(S::StartFailed), L"DesktopOrg", MB_ICONERROR);
        return 1;
    }
    // Zones first: the tray can take seconds to answer at logon, and a warning waits for the user.
    std::vector<std::wstring> warnings, notes;
    LoadConfig(warnings, notes);
    RefreshBackdrop();
    AddTray();
    std::wstring taken;
    if (!RegisterHotKey(m_hwnd, HotkeyToggle, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'D')) taken = L"Ctrl+Shift+D";
    if (!RegisterHotKey(m_hwnd, HotkeyEdit, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'E')) taken += (taken.empty() ? L"" : L", ") + std::wstring(L"Ctrl+Shift+E");
    if (!taken.empty()) Notify(Format(S::HotkeyBusy, {taken}), NIIF_WARNING);
    else for (const std::wstring& n : notes) Notify(n);
    m_busy = true;  // no command may start underneath a message box
    for (const std::wstring& w : warnings) Warn(w);
    m_busy = false;
    SetTimer(m_hwnd, TimerWatch, 3000, nullptr);
    SetTimer(m_hwnd, TimerTrim, 5000, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

void App::LoadConfig(std::vector<std::wstring>& warnings, std::vector<std::wstring>& notes) {
    LoadedConfig c = m_store.Load();
    m_zones = c.zones;
    m_configStatus = c.status;
    if (c.status == LoadedConfig::Missing || c.status == LoadedConfig::Corrupt || c.status == LoadedConfig::Unreadable)
        m_zones = MakeDefaultZones(PrimaryWorkArea(), DpiAt(PrimaryWorkArea()));
    if (c.status == LoadedConfig::Corrupt) warnings.push_back(Format(S::ConfigCorrupt, {c.backup}));
    if (c.status == LoadedConfig::Unreadable) warnings.push_back(Format(S::ConfigUnreadable, {c.backup}));
    if (c.status == LoadedConfig::Loaded && c.skipped > 0) warnings.push_back(Format(S::ConfigPartial, {std::to_wstring(c.skipped), c.backup}));
    if (c.status == LoadedConfig::Upgraded) {
        if (c.rulesLost) warnings.push_back(T(S::ConfigRulesLost));
        else notes.push_back(Format(S::ConfigUpgraded, {c.backup}));
    }
}

void App::AddTray() {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = m_hwnd;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = WM_TRAY;
    n.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    lstrcpynW(n.szTip, L"DesktopOrg " WIDE(DESKTOPORG_VERSION), ARRAYSIZE(n.szTip));
    if (!Shell_NotifyIconW(NIM_ADD, &n)) Shell_NotifyIconW(NIM_MODIFY, &n);
}

void App::Notify(const std::wstring& text, DWORD icon) {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = m_hwnd;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = icon;
    lstrcpynW(n.szInfoTitle, L"DesktopOrg", ARRAYSIZE(n.szInfoTitle));
    // Windows shows at most 255 characters; end a longer text visibly rather than mid-word.
    const size_t room = ARRAYSIZE(n.szInfo) - 1;
    lstrcpynW(n.szInfo, (text.size() > room ? text.substr(0, room - 1) + L"\x2026" : text).c_str(), ARRAYSIZE(n.szInfo));
    // At logon the taskbar may not exist yet; shown once it announces itself.
    if (Shell_NotifyIconW(NIM_MODIFY, &n)) m_unshown.clear();
    else { m_unshown = text; m_unshownIcon = icon; }
}

void App::Notify(const Summary& s) {
    if (s.text.empty()) return;
    Notify(s.text, s.level == Level::Error ? NIIF_ERROR : s.level == Level::Warning ? NIIF_WARNING : NIIF_INFO);
}

void App::RefreshBackdrop() {
    m_shownLayout = ScreenLayout();
    m_fallbackChecks = 0;
    if (!m_visible || m_editing) { m_backdrop.Clear(); return; }
    m_backdrop.Show(BringOnScreen(m_zones));
}

// Settings change messages are frequent; redraw only when the screen layout really differs.
void App::OnEnvironmentChanged() {
    if (m_shownLayout == ScreenLayout() && m_backdrop.IsAlive()) return;
    RefreshBackdrop();
}

void App::Sort() {
    std::vector<Zone> zones = BringOnScreen(m_zones);
    const ScreenInfo screen = MakeScreenInfo();
    DesktopView& view = m_desktop;
    view.Connect();  // a failed connection shows up as a failed read
    SortReport r;
    ActionResult res = SortDesktop(view, zones, screen, false, r);
    if (res == ActionResult::AutoArrange) {
        if (MessageBoxW(m_hwnd, T(S::AutoArrangeAsk), L"DesktopOrg", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) != IDYES) return;
        res = SortDesktop(view, zones, screen, true, r);
    }
    if (!r.before.empty()) m_undo = r.before;  // also after a partial failure
    Notify(SortSummary(res, r, zones));
}

void App::Undo() {
    if (m_undo.empty()) return;
    DesktopView& view = m_desktop;
    view.Connect();
    int n = 0;
    ActionResult r = RestoreIcons(view, m_undo, n);
    if (r == ActionResult::Ok || r == ActionResult::Misplaced) m_undo.clear();
    Notify(UndoSummary(r, n));
}

void App::Edit() {
    m_editing = true;
    m_backdrop.Clear();
    std::vector<Zone> shown = BringOnScreen(m_zones);
    ZoneEditor editor(shown);
    DesktopView& view = m_desktop;
    DesktopSnapshot desk;
    if (view.Connect() && view.Read(desk)) {
        // With "align to grid" on, a zone holding icons moves by whole cells so they keep their places in it.
        std::vector<Pt> steps = MoveSteps(desk, shown);
        for (size_t i = 0; i < steps.size(); ++i) editor.Zones()[i].moveStep = steps[i];
    }
    bool apply = RunEditMode(editor);
    m_editing = false;
    if (apply) {
        AlignMovedZones(desk, shown, MakeScreenInfo(), editor);
        m_zones = editor.Result(m_zones);
        m_visible = true;
        if (!m_store.Save(m_zones)) Warn(Format(S::SaveFailed, {m_store.Path()}));
        DesktopView& mover = m_desktop;
        mover.Connect();
        const ScreenInfo screen = MakeScreenInfo();
        Notify(MoveSummary(MoveIconsWithZones(mover, shown, editor, &screen)));
    }
    if (IsWindow(m_hwnd)) RefreshBackdrop();
}

void App::CopyDiagnostics() {
    Diagnostics d;
    d.version = WIDE(DESKTOPORG_VERSION);
    // The version API lies to programs without a matching manifest entry; this one does not.
    struct { ULONG size, major, minor, build, platform; WCHAR sp[128]; } os{};
    os.size = sizeof(os);
    using Fn = LONG (WINAPI*)(void*);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
        if (Fn get = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))) get(&os);
    d.windows = std::to_wstring(os.major) + L"." + std::to_wstring(os.minor) + L" build " + std::to_wstring(os.build);
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"?";
    GetUserDefaultLocaleName(locale, ARRAYSIZE(locale));
    d.language = locale;
    static const wchar_t* const kStatus[] = {L"none yet", L"loaded", L"upgraded from v1", L"was damaged", L"could not be read"};
    d.config = kStatus[m_configStatus];
    d.monitors = ScreenLayout();
    d.desktopRead = m_desktop.Connect() && m_desktop.Read(d.desktop);
    d.listDpi = m_desktop.ListWindow() ? static_cast<int>(GetDpiForWindow(m_desktop.ListWindow())) : 0;
    for (IconInfo& i : d.desktop.icons) { i.id.clear(); i.name.clear(); }  // positions only
    d.zones = m_zones;
    d.visible = m_visible;
    d.behindIcons = !m_backdrop.UsesFallback();
    d.autostart = IsAutostartOn();
    const std::wstring text = DiagnosticsText(d);

    bool copied = false;
    if (OpenClipboard(m_hwnd)) {
        EmptyClipboard();
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* p = GlobalLock(mem)) {
                memcpy(p, text.c_str(), bytes);
                GlobalUnlock(mem);
                copied = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
            }
            if (!copied) GlobalFree(mem);
        }
        CloseClipboard();
    }
    if (copied) Notify(T(S::DiagnosticsCopied));
    else MessageBoxW(m_hwnd, text.c_str(), L"DesktopOrg", MB_ICONINFORMATION | MB_SETFOREGROUND);  // Ctrl+C copies a message box
}

void App::Execute(int cmd) {
    if (cmd == CmdExit) { DestroyWindow(m_hwnd); return; }
    // Calls into Explorer and message boxes pump messages, so a second command can arrive meanwhile.
    if (m_busy) return;
    m_busy = true;
    switch (cmd) {
    case CmdSort: Sort(); break;
    case CmdUndo: Undo(); break;
    case CmdEdit: Edit(); break;
    case CmdToggle: m_visible = !m_visible; RefreshBackdrop(); break;
    case CmdAutostart: if (!SetAutostart(!IsAutostartOn())) Warn(T(S::AutostartFailed)); break;
    case CmdDiagnostics: CopyDiagnostics(); break;
    }
    m_busy = false;
    m_desktop.Disconnect();
    if (IsWindow(m_hwnd)) SetTimer(m_hwnd, TimerTrim, 5000, nullptr);
}

void App::ShowMenu() {
    UINT idle = m_busy ? MF_GRAYED : MF_ENABLED;
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | idle, CmdSort, T(S::MenuSort));
    AppendMenuW(m, MF_STRING | (m_undo.empty() ? MF_GRAYED : idle), CmdUndo, T(S::MenuUndo));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | idle, CmdEdit, T(S::MenuEdit));
    AppendMenuW(m, MF_STRING | idle, CmdToggle, T(m_visible ? S::MenuHide : S::MenuShow));
    AppendMenuW(m, MF_STRING | idle | (IsAutostartOn() ? MF_CHECKED : 0), CmdAutostart, T(S::MenuAutostart));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | idle, CmdDiagnostics, T(S::MenuDiagnostics));
    AppendMenuW(m, MF_STRING, CmdExit, T(S::MenuExit));
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(m_hwnd);  // otherwise the menu does not close when clicking elsewhere
    m_menuOpen = true;
    m_afterMenu = 0;
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, m_hwnd, nullptr);
    m_menuOpen = false;
    DestroyMenu(m);
    PostMessageW(m_hwnd, WM_NULL, 0, 0);
    if (!cmd) cmd = m_afterMenu;
    if (cmd) PostMessageW(m_hwnd, WM_COMMAND, cmd, 0);
}

LRESULT CALLBACK App::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->Handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT App::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == m_taskbarCreated && msg != 0) {  // Explorer restarted
        AddTray();
        if (!m_unshown.empty()) Notify(std::wstring(m_unshown), m_unshownIcon);
        m_shownLayout.clear();  // forces a redraw
        SetTimer(m_hwnd, TimerRefresh, 1000, nullptr);
        return 0;
    }
    switch (msg) {
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP && !m_menuOpen) ShowMenu();
        else if (LOWORD(lp) == WM_LBUTTONDBLCLK) Execute(CmdToggle);
        return 0;
    case WM_ALREADY: Notify(T(S::AlreadyRunning)); return 0;
    case WM_HOTKEY: {
        int cmd = wp == HotkeyToggle ? CmdToggle : CmdEdit;
        // Not inside the menu's own message loop: close the menu and run the command after it.
        if (m_menuOpen) { m_afterMenu = cmd; EndMenu(); } else Execute(cmd);
        return 0;
    }
    case WM_COMMAND: Execute(LOWORD(wp)); return 0;
    case WM_TIMER:
        if (wp == TimerRefresh) { KillTimer(m_hwnd, TimerRefresh); OnEnvironmentChanged(); }
        else if (wp == TimerTrim && !m_busy && !m_menuOpen) {
            // Idle again: hand back the memory the last operation needed. Windows pages in what is used later.
            KillTimer(m_hwnd, TimerTrim);
            SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
        }
        else if (wp == TimerWatch && m_visible && !m_editing && !m_busy) {
            if (!m_backdrop.IsAlive()) RefreshBackdrop();
            // Explorer was not ready: move behind the icons once that is possible, and say so only if it lasts.
            else if (m_backdrop.UsesFallback()) {
                // Asking means a message to Explorer: every 3 seconds at first, then once a minute.
                const int check = m_fallbackChecks++;
                if (check >= 10 && check % 20 != 0) return 0;
                if (m_backdrop.CanLeaveFallback()) RefreshBackdrop();
                else if (check == 9 && !m_fallbackTold) {
                    m_fallbackTold = true;
                    Notify(T(S::BackdropFallback), NIIF_WARNING);
                }
            }
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        SetTimer(m_hwnd, TimerRefresh, 1000, nullptr);  // these arrive in bursts
        break;
    case WM_DESTROY: {
        NOTIFYICONDATAW n{};
        n.cbSize = sizeof(n);
        n.hWnd = m_hwnd;
        n.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &n);
        m_backdrop.Clear();
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    // DESKTOPORG_LANG=zh-TW or en overrides the Windows display language.
    wchar_t lang[16] = L"";
    DWORD len = GetEnvironmentVariableW(L"DESKTOPORG_LANG", lang, ARRAYSIZE(lang));
    SetChinese(len > 0 && len < ARRAYSIZE(lang) ? CompareStringOrdinal(lang, 2, L"zh", 2, TRUE) == CSTR_EQUAL
                                                 : SystemUsesTraditionalChinese());
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\DesktopOrg.SingleInstance");
    // Access denied: a copy started "as administrator" holds it.
    if ((mutex && GetLastError() == ERROR_ALREADY_EXISTS) || (!mutex && GetLastError() == ERROR_ACCESS_DENIED)) {
        if (HWND other = FindWindowW(kMainClass, nullptr)) PostMessageW(other, WM_ALREADY, 0, 0);
        if (mutex) CloseHandle(mutex);
        return 0;
    }
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    int rc;
    { App app; rc = app.Run(inst); }
    if (SUCCEEDED(com)) CoUninitialize();
    if (mutex) CloseHandle(mutex);
    return rc;
}
