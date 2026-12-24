#include "actions.h"
#include "autostart.h"
#include "backdrop.h"
#include "commands.h"
#include "config_store.h"
#include "edit_window.h"
#include "resource.h"
#include "rules.h"
#include "screen.h"
#include "strings.h"
#include <shellapi.h>

namespace {

const UINT WM_TRAY = WM_APP + 1;
const UINT WM_ALREADY = WM_APP + 2;  // sent by a second instance
enum { TimerWatch = 1, TimerRefresh = 2 };
enum { HotkeyToggle = 1, HotkeyEdit = 2 };

class App {
public:
    int Run(HINSTANCE inst);

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void LoadConfig();
    std::vector<Zone> DefaultZones() const;
    void AddTray();
    void Notify(const std::wstring& text, DWORD icon = NIIF_INFO);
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
    bool m_visible = true, m_editing = false, m_busy = false, m_fallbackTold = false;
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

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

std::vector<Zone> App::DefaultZones() const {
    // On the right: Windows puts new icons on the left.
    Box w = PrimaryWorkArea();
    int dpi = DpiAt(w), width = Scale(340, dpi), height = Scale(300, dpi), gap = Scale(24, dpi);
    Zone docs, media;
    docs.rect = {w.right - gap - width, w.top + gap, w.right - gap, w.top + gap + height};
    docs.name = T(S::DefaultDocs);
    docs.color = RGB(50, 100, 150);
    docs.rules = ParseRules(L".pdf, .doc, .docx, .xls, .xlsx, .ppt, .pptx, .txt");
    media = docs;
    media.rect = docs.rect.Offset(0, height + gap);
    media.name = T(S::DefaultMedia);
    media.color = RGB(150, 100, 50);
    media.rules = ParseRules(L".jpg, .jpeg, .png, .gif, .mp4, .mp3");
    return {docs, media};
}

void App::LoadConfig() {
    LoadedConfig c = m_store.Load();
    m_zones = c.zones;
    if (c.status == LoadedConfig::Missing || c.status == LoadedConfig::Corrupt) m_zones = DefaultZones();
    if (c.status == LoadedConfig::Corrupt) Warn(Format(S::ConfigCorrupt, {c.backup}));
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
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

void App::RefreshBackdrop() {
    if (!m_visible || m_editing) { m_backdrop.Clear(); return; }
    bool ok = m_backdrop.Show(BringOnScreen(m_zones));
    // Not while Explorer is still starting; the watch timer tries again.
    if (ok && m_backdrop.UsesFallback() && m_backdrop.IsAlive() && !m_fallbackTold) {
        m_fallbackTold = true;
        Notify(T(S::BackdropFallback), NIIF_WARNING);
    }
}

void App::Sort() {
    std::vector<Zone> zones = BringOnScreen(m_zones);
    SortReport r;
    ActionResult res = SortDesktop(zones, false, r);
    if (res == ActionResult::AutoArrange) {
        if (MessageBoxW(m_hwnd, T(S::AutoArrangeAsk), L"DesktopOrg", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) != IDYES) return;
        res = SortDesktop(zones, true, r);
    }
    if (!r.before.empty()) m_undo = r.before;  // also after a partial failure
    if (res == ActionResult::Failed) { Notify(T(S::SortFailed), NIIF_ERROR); return; }

    std::wstring text;
    bool overflow = false;
    for (size_t i = 0; i < r.overflow.size(); ++i)
        if (r.overflow[i] > 0) {
            overflow = true;
            text += L"\n" + Format(S::SortOverflow, {zones[i].name, std::to_wstring(r.overflow[i])});
        }
    if (r.placed == 0 && !overflow) { Notify(T(S::SortNothing)); return; }
    if (res == ActionResult::Misplaced) text += std::wstring(L"\n") + T(S::SortPartial);
    Notify(Format(S::SortDone, {std::to_wstring(r.placed)}) + text, text.empty() ? NIIF_INFO : NIIF_WARNING);
}

void App::Undo() {
    if (m_undo.empty()) return;
    int n = 0;
    ActionResult r = RestoreIcons(m_undo, n);
    if (r == ActionResult::Failed || r == ActionResult::AutoArrange) { Notify(T(S::UndoFailed), NIIF_ERROR); return; }
    m_undo.clear();
    std::wstring text = Format(S::UndoDone, {std::to_wstring(n)});
    if (r == ActionResult::Misplaced) text += std::wstring(L"\n") + T(S::SortPartial);
    Notify(text);
}

void App::Edit() {
    m_editing = true;
    m_backdrop.Clear();
    std::vector<Zone> shown = BringOnScreen(m_zones);
    ZoneEditor editor(shown);
    bool apply = RunEditMode(editor);
    m_editing = false;
    if (apply) {
        m_zones = editor.Result(m_zones);
        m_visible = true;
        if (!m_store.Save(m_zones)) Warn(Format(S::SaveFailed, {m_store.Path()}));
        ActionResult r = MoveIconsWithZones(shown, editor);
        if (r == ActionResult::AutoArrange) Notify(T(S::MoveSkipped), NIIF_WARNING);
        else if (r == ActionResult::Failed) Notify(T(S::MoveFailed), NIIF_ERROR);
        else if (r == ActionResult::Misplaced) Notify(T(S::SortPartial), NIIF_WARNING);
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
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, m_hwnd, nullptr);
    DestroyMenu(m);
    PostMessageW(m_hwnd, WM_NULL, 0, 0);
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
        SetTimer(m_hwnd, TimerRefresh, 1000, nullptr);
        return 0;
    }
    switch (msg) {
    case WM_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP) ShowMenu();
        else if (LOWORD(lp) == WM_LBUTTONDBLCLK) Execute(CmdToggle);
        return 0;
    case WM_ALREADY: Notify(T(S::AlreadyRunning)); return 0;
    case WM_HOTKEY: Execute(wp == HotkeyToggle ? CmdToggle : CmdEdit); return 0;
    case WM_COMMAND: Execute(LOWORD(wp)); return 0;
    case WM_TIMER:
        if (wp == TimerRefresh) { KillTimer(m_hwnd, TimerRefresh); RefreshBackdrop(); }
        else if (wp == TimerWatch && m_visible && !m_editing && !m_backdrop.IsAlive()) RefreshBackdrop();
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
    SetChinese(SystemUsesTraditionalChinese());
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
