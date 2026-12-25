#include "edit_window.h"
#include "dialogs.h"
#include "resource.h"
#include "rules.h"
#include "screen.h"
#include "ui_text.h"
#include "zone_painter.h"
#include <algorithm>

namespace {

const int  kMinSize = 60;
const BYTE kOverlayAlpha = 185;
const COLORREF kPalette[] = {RGB(80, 120, 160), RGB(150, 100, 50), RGB(70, 140, 90), RGB(130, 90, 150)};
enum { CmdRename = 1, CmdColor, CmdRules, CmdDelete };

class EditWindow {
public:
    explicit EditWindow(ZoneEditor& e) : m_editor(e) {}
    bool Run();

private:
    enum class Drag { None, Create, Move, Resize };

    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static INT_PTR CALLBACK BarProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void Finish(bool apply) { m_done = true; m_apply = apply; }
    void PlaceBar();
    void Paint();
    void DrawZone(HDC dc, const Zone& z, const Box& r) const;
    Box  DragBox() const;
    void EndDrag(bool commit);
    void SetCursorFor(Pt p) const;
    void ShowMenu(int index, POINT at);
    void EditRules(int index);
    Pt   CursorPoint(LPARAM lp) const { return {GET_X_LPARAM(lp) + m_origin.x, GET_Y_LPARAM(lp) + m_origin.y}; }
    void Redraw() { InvalidateRect(m_hwnd, nullptr, FALSE); }

    ZoneEditor& m_editor;
    HWND m_hwnd = nullptr, m_bar = nullptr;
    Pt   m_origin;  // screen position of our client area
    bool m_done = false, m_apply = false;
    Drag m_drag = Drag::None;
    int  m_index = -1, m_edges = 0;
    Pt   m_from, m_to;
};

int EdgeMargin(Pt p) { return Scale(8, DpiAt({p.x, p.y, p.x + 1, p.y + 1})); }

bool EditWindow::Run() {
    static const ATOM atom = [] {
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"DesktopOrgEdit";
        return RegisterClassW(&wc);
    }();
    if (!atom) return false;

    Box v = VirtualScreen();
    m_origin = {v.left, v.top};
    m_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DesktopOrgEdit", L"DesktopOrg", WS_POPUP,
                             v.left, v.top, v.Width(), v.Height(), nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!m_hwnd) return false;
    SetLayeredWindowAttributes(m_hwnd, 0, kOverlayAlpha, LWA_ALPHA);
    m_bar = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_EDITBAR), m_hwnd, BarProc,
                               reinterpret_cast<LPARAM>(this));
    ShowWindow(m_hwnd, SW_SHOW);
    PlaceBar();
    SetForegroundWindow(m_hwnd);
    SetFocus(m_hwnd);

    MSG msg;
    while (!m_done) {
        BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got <= 0) {
            if (got == 0) PostQuitMessage(static_cast<int>(msg.wParam));  // let the main loop see it too
            break;
        }
        bool ours = msg.hwnd == m_hwnd || msg.hwnd == m_bar || IsChild(m_bar, msg.hwnd);
        // A key still held from closing a dialog repeats; only a fresh press counts here.
        const bool repeat = msg.message == WM_KEYDOWN && (msg.lParam & (1 << 30)) != 0;
        if (repeat && ours && (msg.wParam == VK_ESCAPE || msg.wParam == VK_RETURN)) continue;
        if (msg.message == WM_KEYDOWN && ours && msg.wParam == VK_ESCAPE) {
            if (m_drag != Drag::None) EndDrag(false); else Finish(false);
            continue;
        }
        if (msg.message == WM_KEYDOWN && ours && msg.wParam == VK_RETURN && m_drag == Drag::None) {
            Finish(GetDlgCtrlID(msg.hwnd) != IDCANCEL);
            continue;
        }
        if (m_bar && IsDialogMessageW(m_bar, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (m_bar) DestroyWindow(m_bar);
    if (m_hwnd) DestroyWindow(m_hwnd);
    return m_apply;
}

void EditWindow::PlaceBar() {
    if (!m_bar) return;
    Box w = PrimaryWorkArea();
    SetWindowPos(m_bar, nullptr, w.left, w.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT r;
    GetWindowRect(m_bar, &r);
    SetWindowPos(m_bar, HWND_TOPMOST, (w.left + w.right - (r.right - r.left)) / 2, w.top + 16, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

INT_PTR CALLBACK EditWindow::BarProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(dlg, DWLP_USER, lp);
        SetDlgItemTextW(dlg, IDC_PROMPT, T(S::EditHint));
        SetDlgItemTextW(dlg, IDOK, T(S::Done));
        SetDlgItemTextW(dlg, IDCANCEL, T(S::Cancel));
        return FALSE;
    }
    if (msg == WM_LBUTTONDOWN) {  // it may cover a zone, so let it be dragged away
        ReleaseCapture();
        SendMessageW(dlg, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return TRUE;
    }
    if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        reinterpret_cast<EditWindow*>(GetWindowLongPtrW(dlg, DWLP_USER))->Finish(LOWORD(wp) == IDOK);
        return TRUE;
    }
    return FALSE;
}

LRESULT CALLBACK EditWindow::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<EditWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<EditWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->Handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT EditWindow::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Paint(); return 0;
    case WM_CLOSE: Finish(false); return 0;
    // A dialog disables this window while it is open; the bar must not stay clickable behind it.
    case WM_ENABLE: if (m_bar) EnableWindow(m_bar, wp != 0); return 0;
    case WM_DPICHANGED: return 0;  // always covers the virtual screen in physical pixels

    case WM_DISPLAYCHANGE: {
        Box v = VirtualScreen();
        m_origin = {v.left, v.top};
        SetWindowPos(m_hwnd, nullptr, v.left, v.top, v.Width(), v.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
        PlaceBar();
        Redraw();
        return 0;
    }

    case WM_SETCURSOR:
        if (reinterpret_cast<HWND>(wp) == m_hwnd && LOWORD(lp) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            SetCursorFor({int(p.x), int(p.y)});
            return TRUE;
        }
        break;

    case WM_LBUTTONDOWN: {
        Pt p = CursorPoint(lp);
        m_from = m_to = p;
        m_index = m_editor.HitTest(p, EdgeMargin(p), &m_edges);
        m_drag = m_index < 0 ? Drag::Create : m_edges ? Drag::Resize : Drag::Move;
        SetCapture(m_hwnd);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (m_drag != Drag::None) {
            // The window spans every monitor: repaint only where the dragged box was and is.
            const Box before = DragBox();
            m_to = CursorPoint(lp);
            for (const Box& b : {before, DragBox()}) {
                RECT r = ToRect(b.Offset(-m_origin.x, -m_origin.y));
                InflateRect(&r, 2, 2);
                InvalidateRect(m_hwnd, &r, FALSE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (m_drag != Drag::None) { m_to = CursorPoint(lp); EndDrag(true); }
        return 0;
    case WM_CAPTURECHANGED:
        if (m_drag != Drag::None) { m_drag = Drag::None; Redraw(); }
        return 0;

    case WM_RBUTTONUP: {
        if (m_drag != Drag::None) return 0;
        int i = m_editor.HitTest(CursorPoint(lp), 0);
        POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ClientToScreen(m_hwnd, &at);
        if (i >= 0) ShowMenu(i, at);
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        int i = m_editor.HitTest(CursorPoint(lp), 0);
        if (i >= 0) EditRules(i);
        return 0;
    }
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}

void EditWindow::SetCursorFor(Pt p) const {
    int edges = m_edges, i = m_index;
    if (m_drag == Drag::None) i = m_editor.HitTest(p, EdgeMargin(p), &edges);
    LPCWSTR id = IDC_CROSS;
    if (m_drag != Drag::Create && i >= 0) {
        bool h = edges & (EdgeLeft | EdgeRight), v = edges & (EdgeTop | EdgeBottom);
        bool nwse = edges == (EdgeLeft | EdgeTop) || edges == (EdgeRight | EdgeBottom);
        id = h && v ? (nwse ? IDC_SIZENWSE : IDC_SIZENESW) : h ? IDC_SIZEWE : v ? IDC_SIZENS : IDC_SIZEALL;
    }
    SetCursor(LoadCursorW(nullptr, id));
}

Box EditWindow::DragBox() const {
    int dx = m_to.x - m_from.x, dy = m_to.y - m_from.y;
    if (m_drag == Drag::Create) return ZoneEditor::DragCreate(m_from, m_to);
    const Box& r = m_editor.Zones()[m_index].zone.rect;
    if (m_drag == Drag::Move) { Pt d = m_editor.SnappedMove(m_index, dx, dy); return r.Offset(d.x, d.y); }
    return ZoneEditor::DragResize(r, m_edges, dx, dy, kMinSize);
}

void EditWindow::EndDrag(bool commit) {
    Drag kind = m_drag;
    Box r = DragBox();
    m_drag = Drag::None;  // before ReleaseCapture, which sends WM_CAPTURECHANGED
    ReleaseCapture();
    Redraw();
    if (!commit) return;
    if (kind == Drag::Move) {
        Pt d = m_editor.SnappedMove(m_index, m_to.x - m_from.x, m_to.y - m_from.y);
        m_editor.Move(m_index, d.x, d.y);
    } else if (kind == Drag::Resize) {
        m_editor.SetRect(m_index, r);
    } else if (r.Width() >= kMinSize && r.Height() >= kMinSize) {
        Zone z;
        z.rect = r;
        z.color = kPalette[m_editor.Zones().size() % (sizeof(kPalette) / sizeof(kPalette[0]))];
        z.name = T(S::NewZone);
        if (AskName(m_hwnd, z.name)) {
            int i = m_editor.Add(z);
            Redraw();
            EditRules(i);
        }
    }
}

void EditWindow::ShowMenu(int i, POINT at) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, CmdRules, T(S::ZoneRules));
    AppendMenuW(m, MF_STRING, CmdRename, T(S::ZoneRename));
    AppendMenuW(m, MF_STRING, CmdColor, T(S::ZoneColor));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, CmdDelete, T(S::ZoneDelete));
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, at.x, at.y, 0, m_hwnd, nullptr);
    DestroyMenu(m);
    Zone& z = m_editor.Zones()[i].zone;
    if (cmd == CmdRename) AskName(m_hwnd, z.name);
    else if (cmd == CmdColor) AskColor(m_hwnd, z.color);
    else if (cmd == CmdRules) EditRules(i);
    else if (cmd == CmdDelete) m_editor.Remove(i);
    Redraw();
}

void EditWindow::EditRules(int index) {
    std::vector<std::wstring> rules = m_editor.Zones()[index].zone.rules;
    if (!AskRules(m_hwnd, m_editor.Zones()[index].zone.name, rules)) return;

    std::vector<RuleConflict> taken = m_editor.Conflicts(index, rules);
    std::wstring list;
    for (const RuleConflict& c : taken)
        list += (list.empty() ? L"" : L"\n") + RuleLabel(c.rule) + L"  -  " + m_editor.Zones()[c.owner].zone.name;
    if (!taken.empty() &&
        MessageAtCursor(m_hwnd, Format(S::RulesConflict, {list}), MB_YESNO | MB_ICONQUESTION) != IDYES) {
        rules.erase(std::remove_if(rules.begin(), rules.end(), [&](const std::wstring& r) {
            return std::any_of(taken.begin(), taken.end(), [&](const RuleConflict& c) { return c.rule == r; }); }), rules.end());
    }
    m_editor.SetRules(index, rules);
    Redraw();
}

void EditWindow::DrawZone(HDC dc, const Zone& z, const Box& at) const {
    int dpi = DpiAt(at);
    RECT r = ToRect(at.Offset(-m_origin.x, -m_origin.y));
    HBRUSH b = CreateSolidBrush(z.color);
    FillRect(dc, &r, b);
    DeleteObject(b);
    FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

    HFONT font = CreateTitleFont(dpi);
    HGDIOBJ old = SelectObject(dc, font);
    const UINT fmt = DT_CENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
    const int pad = Scale(8, dpi);
    RECT t{r.left + pad, r.top, r.right - pad, r.top + TitleHeight(dpi)};
    DrawTextW(dc, z.name.c_str(), -1, &t, fmt | DT_VCENTER | DT_SINGLELINE);
    std::wstring rules;
    for (const auto& x : z.rules) rules += (rules.empty() ? L"" : L", ") + RuleLabel(x);
    t = {r.left + pad, t.bottom, r.right - pad, r.bottom - pad};
    if (t.bottom > t.top) DrawTextW(dc, rules.c_str(), -1, &t, fmt | DT_WORDBREAK);
    SelectObject(dc, old);
    DeleteObject(font);
}

void EditWindow::Paint() {
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(m_hwnd, &ps);
    RECT c;
    GetClientRect(m_hwnd, &c);
    // Buffer only the part that needs painting: the window spans every monitor.
    const RECT& part = ps.rcPaint;
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = dc ? CreateCompatibleBitmap(screen, part.right - part.left, part.bottom - part.top) : nullptr;
    if (!bmp) {
        if (dc) DeleteDC(dc);
        EndPaint(m_hwnd, &ps);
        return;
    }
    HGDIOBJ old = SelectObject(dc, bmp);
    SetViewportOrgEx(dc, -part.left, -part.top, nullptr);

    HBRUSH back = CreateSolidBrush(RGB(24, 24, 28));
    FillRect(dc, &c, back);
    DeleteObject(back);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    const auto& zones = m_editor.Zones();
    const Box dirty = Box{part.left, part.top, part.right, part.bottom}.Offset(m_origin.x, m_origin.y);
    for (size_t i = 0; i < zones.size(); ++i) {
        bool dragged = int(i) == m_index && (m_drag == Drag::Move || m_drag == Drag::Resize);
        const Box at = dragged ? DragBox() : zones[i].zone.rect;
        if (at.Intersects(dirty)) DrawZone(dc, zones[i].zone, at);
    }
    if (m_drag == Drag::Create) {
        RECT r = ToRect(DragBox().Offset(-m_origin.x, -m_origin.y));
        HPEN pen = CreatePen(PS_DASH, 1, RGB(255, 255, 255));
        HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, r.left, r.top, r.right, r.bottom);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    BitBlt(screen, part.left, part.top, part.right - part.left, part.bottom - part.top, dc, part.left, part.top, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(m_hwnd, &ps);
}

}  // namespace

bool RunEditMode(ZoneEditor& editor) { return EditWindow(editor).Run(); }
