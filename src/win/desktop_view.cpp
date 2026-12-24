#include "desktop_view.h"
#include <exdisp.h>
#include <shlwapi.h>
#include <algorithm>
#include <map>

bool DesktopView::Connect() {
    m_view.Reset();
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

static int Mod(int v, int m) { v %= m; return v < 0 ? v + m : v; }

bool DesktopView::Read(DesktopIcons& out) const {
    out = DesktopIcons();
    if (!m_view) return false;

    POINT spacing{};
    if (FAILED(m_view->GetSpacing(&spacing)) || spacing.x <= 0 || spacing.y <= 0) return false;
    out.grid.cellW = spacing.x;
    out.grid.cellH = spacing.y;

    FOLDERVIEWMODE mode{};
    int size = 48;
    if (FAILED(m_view->GetViewModeAndIconSize(&mode, &size)) || size <= 0) size = 48;
    out.grid.iconOffset = {std::max(0, (int(spacing.x) - size) / 2), 2};

    DWORD flags = 0;
    if (SUCCEEDED(m_view->GetCurrentFolderFlags(&flags))) {
        out.autoArrange = (flags & FWF_AUTOARRANGE) != 0;
        out.grid.snap = (flags & FWF_SNAPTOGRID) != 0;
    }

    POINT origin{};
    ClientToScreen(m_list, &origin);

    int count = 0;
    if (FAILED(m_view->ItemCount(SVGIO_ALLVIEW, &count))) return false;
    std::map<int, int> phaseX, phaseY;
    for (int i = 0; i < count; ++i) {
        PITEMID_CHILD raw = nullptr;
        if (FAILED(m_view->Item(i, &raw)) || !raw) continue;  // vanished meanwhile
        PidlPtr pidl((ITEMIDLIST_RELATIVE*)raw);  // C cast: drops the SDK's __unaligned
        POINT p{};
        IconInfo info;
        if (FAILED(m_view->GetItemPosition(raw, &p))) continue;
        // Desktop children are relative to the root of the shell namespace, so this is an absolute ID list.
        if (!Describe(reinterpret_cast<PCUIDLIST_ABSOLUTE>(raw), info)) {
            info.kind = ItemKind::System;  // unknown: never moved, still an obstacle
            info.id = L"?" + std::to_wstring(i);
        }
        info.pos = {int(p.x + origin.x), int(p.y + origin.y)};
        Box cell = IconCell(out.grid, info.pos);
        ++phaseX[Mod(cell.left, out.grid.cellW)];
        ++phaseY[Mod(cell.top, out.grid.cellH)];
        out.icons.push_back(std::move(info));
        out.pidls.push_back(std::move(pidl));
    }

    // Explorer does not expose where its snap grid starts; most icons already sit on it.
    auto common = [](const std::map<int, int>& m) {
        int best = 0, n = 0;
        for (auto& e : m) if (e.second > n) { best = e.first; n = e.second; }
        return best;
    };
    out.grid.snapPhase = {common(phaseX), common(phaseY)};
    return true;
}

bool DesktopView::SetAutoArrange(bool on) const {
    const DWORD want = on ? DWORD(FWF_AUTOARRANGE) : 0;
    if (!m_view || FAILED(m_view->SetCurrentFolderFlags(FWF_AUTOARRANGE, want))) return false;
    DWORD flags = 0;
    return SUCCEEDED(m_view->GetCurrentFolderFlags(&flags)) && (flags & FWF_AUTOARRANGE) == want;
}

bool DesktopView::Position(const DesktopIcons& d, const std::vector<IconMove>& moves) const {
    if (moves.empty()) return true;
    if (!m_view) return false;
    POINT origin{};
    ClientToScreen(m_list, &origin);
    std::vector<PCUITEMID_CHILD> ids;
    std::vector<POINT> pts;
    for (const IconMove& m : moves) {
        ids.push_back(reinterpret_cast<PCUITEMID_CHILD>(d.pidls[m.index].get()));
        pts.push_back({m.to.x - origin.x, m.to.y - origin.y});
    }
    return SUCCEEDED(m_view->SelectAndPositionItems(static_cast<UINT>(ids.size()), ids.data(), pts.data(), SVSI_POSITIONITEM));
}
