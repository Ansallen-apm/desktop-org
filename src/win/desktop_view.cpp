#include "desktop_view.h"
#include "screen.h"
#include <exdisp.h>
#include <shlwapi.h>
#include <algorithm>

namespace {
// Adds the time since the previous mark to one field of the profile, when there is one.
class Stopwatch {
public:
    explicit Stopwatch(DesktopView::Profile* p) : m_profile(p) { if (p) QueryPerformanceCounter(&m_last); }
    void Mark(double DesktopView::Profile::* field) {
        if (!m_profile) return;
        LARGE_INTEGER now, freq;
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&freq);
        m_profile->*field += double(now.QuadPart - m_last.QuadPart) * 1000 / freq.QuadPart;
        m_last = now;
    }
private:
    DesktopView::Profile* m_profile;
    LARGE_INTEGER m_last{};
};
}

// Calls into Explorer wait for its desktop thread, with no limit of their own. If Explorer hangs, this
// gives the pending call up after a while so the program stays usable; the operation then reports failure.
class CallDeadline {
public:
    explicit CallDeadline(DWORD ms = 8000) : m_ms(ms), m_caller(GetCurrentThreadId()) {
        if (FAILED(CoEnableCallCancellation(nullptr))) return;
        m_enabled = true;
        m_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (m_done) m_thread = CreateThread(nullptr, 0, Watch, this, 0, nullptr);
    }
    ~CallDeadline() {
        if (m_done) SetEvent(m_done);
        if (m_thread) { WaitForSingleObject(m_thread, INFINITE); CloseHandle(m_thread); }
        if (m_done) CloseHandle(m_done);
        if (m_enabled) CoDisableCallCancellation(nullptr);
    }
    CallDeadline(const CallDeadline&) = delete;
    CallDeadline& operator=(const CallDeadline&) = delete;

private:
    static DWORD WINAPI Watch(void* p) {
        auto* self = static_cast<CallDeadline*>(p);
        if (WaitForSingleObject(self->m_done, self->m_ms) != WAIT_TIMEOUT) return 0;
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        // Every call still to come in this operation is given up too, one after the other.
        do CoCancelCall(self->m_caller, 0); while (WaitForSingleObject(self->m_done, 200) == WAIT_TIMEOUT);
        if (com) CoUninitialize();
        return 0;
    }
    DWORD  m_ms, m_caller;
    bool   m_enabled = false;
    HANDLE m_done = nullptr, m_thread = nullptr;
};

// Explorer gone, or the call given up on.
static bool IsConnectionLost(HRESULT hr) {
    return hr == RPC_E_DISCONNECTED || hr == RPC_E_SERVER_DIED || hr == RPC_E_SERVER_DIED_DNE || hr == RPC_E_CALL_CANCELED ||
           hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) || hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED);
}

void DesktopView::Disconnect() {
    m_view.Reset();
    m_pidls.clear();
    m_list = nullptr;
}

bool DesktopView::Connect() {
    CallDeadline deadline;
    m_view.Reset();
    m_pidls.clear();
    m_list = nullptr;

    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&windows)))) return false;
    VARIANT loc, empty;
    VariantInit(&loc);
    VariantInit(&empty);
    loc.vt = VT_I4;
    loc.lVal = CSIDL_DESKTOP;
    long hwnd = 0;
    ComPtr<IDispatch> disp;
    if (windows->FindWindowSW(&loc, &empty, SWC_DESKTOP, &hwnd, SWFO_NEEDDISPATCH, &disp) != S_OK || !disp) return false;

    ComPtr<IServiceProvider> services;
    ComPtr<IShellBrowser> browser;
    ComPtr<IShellView> shellView;
    if (FAILED(disp->QueryInterface(IID_PPV_ARGS(&services)))) return false;
    if (FAILED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser)))) return false;
    if (FAILED(browser->QueryActiveShellView(&shellView))) return false;
    if (FAILED(shellView->QueryInterface(IID_PPV_ARGS(&m_view)))) return false;

    HWND view = nullptr;
    if (FAILED(shellView->GetWindow(&view))) return false;
    m_list = FindWindowExW(view, nullptr, L"SysListView32", nullptr);
    return m_list != nullptr;
}

static std::wstring TakeString(PWSTR s) {
    std::wstring r = s ? s : L"";
    CoTaskMemFree(s);
    return r;
}

static bool Describe(PCUIDLIST_ABSOLUTE pidl, IconInfo& out) {
    ComPtr<IShellItem> item;
    if (FAILED(SHCreateItemFromIDList(pidl, IID_PPV_ARGS(&item)))) return false;
    PWSTR s = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &s))) return false;
    out.id = TakeString(s);
    SFGAOF attr = 0;
    item->GetAttributes(SFGAO_FILESYSTEM | SFGAO_FOLDER | SFGAO_STREAM, &attr);
    if (!(attr & SFGAO_FILESYSTEM)) {
        out.kind = ItemKind::System;
        out.name = out.id;
        return true;
    }
    // The user's profile folder icon is a file system folder too, but its parsing name is a "::{guid}".
    if (out.id.rfind(L"::", 0) == 0) out.kind = ItemKind::System;
    else if ((attr & SFGAO_FOLDER) && !(attr & SFGAO_STREAM)) out.kind = ItemKind::Folder;  // .zip has both
    else out.kind = ItemKind::File;
    // Taken from the path, so it is right even when Explorer hides extensions.
    out.name = PathFindFileNameW(out.id.c_str());
    return true;
}

bool DesktopView::Read(DesktopSnapshot& out) {
    out = DesktopSnapshot();
    m_pidls.clear();
    if (!m_view || !m_list) return false;
    CallDeadline deadline;
    Stopwatch watch(profile);

    POINT spacing{};
    if (FAILED(m_view->GetSpacing(&spacing)) || spacing.x <= 0 || spacing.y <= 0) return false;
    FOLDERVIEWMODE mode{};
    int size = 48;
    if (FAILED(m_view->GetViewModeAndIconSize(&mode, &size)) || size <= 0) size = 48;

    DWORD flags = 0;
    if (SUCCEEDED(m_view->GetCurrentFolderFlags(&flags))) {
        out.autoArrange = (flags & FWF_AUTOARRANGE) != 0;
        out.grid.snap = (flags & FWF_SNAPTOGRID) != 0;
    }

    POINT origin{};
    ClientToScreen(m_list, &origin);

    // All item IDs in a few calls into Explorer where possible, else one call per icon.
    std::vector<PidlPtr> items;
    ComPtr<IEnumIDList> all;
    if (SUCCEEDED(m_view->Items(SVGIO_ALLVIEW, IID_PPV_ARGS(&all))) && all) {
        PITEMID_CHILD batch[64];
        ULONG got = 0;
        for (;;) {
            const HRESULT hr = all->Next(ARRAYSIZE(batch), batch, &got);
            if (FAILED(hr)) return false;  // Explorer went away: not the same as an empty desktop
            for (ULONG k = 0; k < got; ++k)
                if (batch[k]) items.emplace_back((ITEMIDLIST_RELATIVE*)batch[k]);  // C cast: drops the SDK's __unaligned
            if (hr != S_OK || got == 0) break;
            got = 0;
        }
    } else {
        int count = 0;
        if (FAILED(m_view->ItemCount(SVGIO_ALLVIEW, &count))) return false;
        for (int i = 0; i < count; ++i) {
            PITEMID_CHILD raw = nullptr;
            if (SUCCEEDED(m_view->Item(i, &raw)) && raw) items.emplace_back((ITEMIDLIST_RELATIVE*)raw);
        }
    }

    watch.Mark(&Profile::enumerate);
    std::map<std::string, IconInfo> known;
    int unknown = 0;
    for (PidlPtr& pidl : items) {
        const PCUITEMID_CHILD raw = reinterpret_cast<PCUITEMID_CHILD>(pidl.get());
        POINT p{};
        const HRESULT found = m_view->GetItemPosition(raw, &p);
        watch.Mark(&Profile::locate);
        // Explorer gone or the call given up on: the rest would be missing, which must not pass for a read.
        if (IsConnectionLost(found)) return false;
        if (FAILED(found)) continue;  // vanished meanwhile
        // Desktop children are relative to the root of the shell namespace, so this is an absolute ID list.
        const PCUIDLIST_ABSOLUTE absolute = reinterpret_cast<PCUIDLIST_ABSOLUTE>(pidl.get());
        const std::string key(reinterpret_cast<const char*>(pidl.get()), ILGetSize(absolute));
        IconInfo info;
        auto seen = m_known.find(key);
        if (seen != m_known.end()) {
            info = seen->second;
        } else {
            if (!Describe(absolute, info)) {
                info.kind = ItemKind::System;  // unknown: never moved, still an obstacle
                info.id = L"?" + std::to_wstring(unknown++);
            }
            if (profile) ++profile->described;
        }
        if (info.id[0] != L'?') known[key] = info;
        info.pos = {int(p.x + origin.x), int(p.y + origin.y)};
        out.icons.push_back(std::move(info));
        m_pidls.push_back(std::move(pidl));
        watch.Mark(&Profile::describe);
    }
    if (profile) { profile->items += static_cast<int>(out.icons.size()); ++profile->reads; }
    if (out.icons.empty() && !items.empty()) return false;  // none could be located: Explorer is not answering
    m_known.swap(known);  // forgets icons that are gone

    // Positions are in real pixels and the icon size is for 100% scaling. The spacing is in real pixels
    // too, but for one scaling only: that of the primary monitor, or on Windows 11 after a live change the
    // one Explorer started with, which the desktop window then still claims. Every monitor is laid out
    // with cells for its own scaling, which do not grow quite in step with it, so icons on the snap grid
    // settle the real size wherever there are enough of them.
    const int claimed = static_cast<int>(GetDpiForWindow(m_list));
    auto measure = [&](const Box& area, int dpi, bool& exact) {
        GridMetrics g = out.grid;
        exact = true;
        for (bool horizontal : {true, false}) {
            const int raw = horizontal ? spacing.x : spacing.y;
            const int scaled = claimed > 0 ? MulDiv(raw, dpi, claimed) : raw;
            int cell = scaled;
            if (out.grid.snap && scaled != raw) {
                std::vector<int> at;
                for (const IconInfo& i : out.icons)
                    if (area.Contains(i.pos)) at.push_back(horizontal ? i.pos.x : i.pos.y);
                std::sort(at.begin(), at.end());
                at.erase(std::unique(at.begin(), at.end()), at.end());
                exact &= at.size() > 1;
                std::vector<int> candidates{scaled};
                for (int k = 1; k <= std::max(8, scaled / 6); ++k) { candidates.push_back(scaled - k); candidates.push_back(scaled + k); }
                candidates.push_back(raw);
                cell = FitSpacing(candidates, at);
            }
            (horizontal ? g.cellW : g.cellH) = cell;
        }
        g.iconOffset = {std::max(0, (g.cellW - MulDiv(size, dpi, 96)) / 2), 2};
        return g;
    };
    const int shown = DpiAt(PrimaryWorkArea());
    out.grid = measure(Box{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)}, shown, out.gridExact);
    const std::vector<int> layout = ScreenLayout();  // 9 numbers per monitor: its rectangle, work area and DPI
    for (size_t k = 0; k + 8 < layout.size(); k += 9) {
        if (layout[k + 8] == shown) continue;
        GridPart part;
        part.area = {layout[k], layout[k + 1], layout[k + 2], layout[k + 3]};
        part.grid = measure(part.area, layout[k + 8], part.exact);
        out.monitors.push_back(part);
    }
    watch.Mark(&Profile::grid);
    return true;
}

bool DesktopView::SetAutoArrange(bool on) {
    const DWORD want = on ? DWORD(FWF_AUTOARRANGE) : 0;
    if (!m_view) return false;
    CallDeadline deadline;
    if (FAILED(m_view->SetCurrentFolderFlags(FWF_AUTOARRANGE, want))) return false;
    DWORD flags = 0;
    return SUCCEEDED(m_view->GetCurrentFolderFlags(&flags)) && (flags & FWF_AUTOARRANGE) == want;
}

bool DesktopView::Position(const std::vector<IconMove>& moves) {
    if (moves.empty()) return true;
    if (!m_view || !m_list) return false;
    POINT origin{};
    ClientToScreen(m_list, &origin);
    std::vector<PCUITEMID_CHILD> ids;
    std::vector<POINT> pts;
    for (const IconMove& m : moves) {
        if (m.index < 0 || m.index >= static_cast<int>(m_pidls.size())) return false;
        ids.push_back(reinterpret_cast<PCUITEMID_CHILD>(m_pidls[m.index].get()));
        pts.push_back({m.to.x - origin.x, m.to.y - origin.y});
    }
    CallDeadline deadline;
    Stopwatch watch(profile);
    const bool ok = SUCCEEDED(m_view->SelectAndPositionItems(static_cast<UINT>(ids.size()), ids.data(), pts.data(), SVSI_POSITIONITEM));
    watch.Mark(&Profile::position);
    if (profile) profile->positioned += static_cast<int>(ids.size());
    return ok;
}

bool DesktopView::Locate(const std::vector<int>& indices, std::vector<Pt>& at, std::vector<char>& found) {
    at.assign(indices.size(), Pt{});
    found.assign(indices.size(), 0);
    if (!m_view || !m_list) return false;
    CallDeadline deadline;
    Stopwatch watch(profile);
    POINT origin{};
    ClientToScreen(m_list, &origin);
    for (size_t k = 0; k < indices.size(); ++k) {
        if (indices[k] < 0 || indices[k] >= static_cast<int>(m_pidls.size())) return false;
        POINT p{};
        const HRESULT hr = m_view->GetItemPosition(reinterpret_cast<PCUITEMID_CHILD>(m_pidls[indices[k]].get()), &p);
        if (IsConnectionLost(hr)) return false;
        if (FAILED(hr)) continue;
        at[k] = {int(p.x + origin.x), int(p.y + origin.y)};
        found[k] = 1;
    }
    watch.Mark(&Profile::locate);
    return true;
}
