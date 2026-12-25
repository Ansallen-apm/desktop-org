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

class App {
public:
    int Run(HINSTANCE inst);

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void LoadConfig();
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

    HWND m_hwnd = nullptr;
    UINT m_taskbarCreated = 0;
    ConfigStore m_store{ConfigStore::DefaultPath()};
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
    AddTray();
    LoadConfig();
    RefreshBackdrop();
    if (!RegisterHotKey(m_hwnd, HotkeyToggle, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'D'))
        Notify(Format(S::HotkeyBusy, {L"Ctrl+Shift+D"}), NIIF_WARNING);
    if (!RegisterHotKey(m_hwnd, HotkeyEdit, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'E'))
        Notify(Format(S::HotkeyBusy, {L"Ctrl+Shift+E"}), NIIF_WARNING);
    SetTimer(m_hwnd, TimerWatch, 3000, nullptr);
    SetTimer(m_hwnd, TimerTrim, 5000, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

void App::LoadConfig() {
    LoadedConfig c = m_store.Load();
    m_zones = c.zones;
    if (c.status == LoadedConfig::Missing || c.status == LoadedConfig::Corrupt || c.status == LoadedConfig::Unreadable)
        m_zones = MakeDefaultZones(PrimaryWorkArea(), DpiAt(PrimaryWorkArea()));
    if (c.status == LoadedConfig::Corrupt) Warn(Format(S::ConfigCorrupt, {c.backup}));
    if (c.status == LoadedConfig::Unreadable) Warn(Format(S::ConfigUnreadable, {c.backup}));
    if (c.status == LoadedConfig::Loaded && c.skipped > 0) Warn(Format(S::ConfigPartial, {std::to_wstring(c.skipped), c.backup}));
    if (c.status == LoadedConfig::Upgraded) {
        if (c.rulesLost) Warn(T(S::ConfigRulesLost));
        else Notify(Format(S::ConfigUpgraded, {c.backup}));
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
    lstrcpynW(n.szTip, L"DesktopOrg", ARRAYSIZE(n.szTip));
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
    lstrcpynW(n.szInfo, text.c_str(), ARRAYSIZE(n.szInfo));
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
    }
    m_busy = false;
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
                if (m_backdrop.CanLeaveFallback()) RefreshBackdrop();
                else if (++m_fallbackChecks == 10 && !m_fallbackTold) {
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
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(kMainClass, nullptr)) PostMessageW(other, WM_ALREADY, 0, 0);
        CloseHandle(mutex);
        return 0;
    }
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    int rc;
    { App app; rc = app.Run(inst); }
    if (SUCCEEDED(com)) CoUninitialize();
    if (mutex) CloseHandle(mutex);
    return rc;
}
