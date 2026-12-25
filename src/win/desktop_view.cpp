#include "desktop_view.h"
#include "screen.h"
#include <exdisp.h>
#include <shlwapi.h>
#include <algorithm>

bool DesktopView::Connect() {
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
        while (SUCCEEDED(all->Next(ARRAYSIZE(batch), batch, &got)) && got > 0) {
            for (ULONG k = 0; k < got; ++k) items.emplace_back((ITEMIDLIST_RELATIVE*)batch[k]);  // C cast: drops the SDK's __unaligned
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

    std::map<std::string, IconInfo> known;
    int unknown = 0;
    for (PidlPtr& pidl : items) {
        const PCUITEMID_CHILD raw = reinterpret_cast<PCUITEMID_CHILD>(pidl.get());
        POINT p{};
        if (FAILED(m_view->GetItemPosition(raw, &p))) continue;  // vanished meanwhile
        // Desktop children are relative to the root of the shell namespace, so this is an absolute ID list.
        const PCUIDLIST_ABSOLUTE absolute = reinterpret_cast<PCUIDLIST_ABSOLUTE>(pidl.get());
        const std::string key(reinterpret_cast<const char*>(pidl.get()), ILGetSize(absolute));
        IconInfo info;
        auto seen = m_known.find(key);
        if (seen != m_known.end()) {
            info = seen->second;
        } else if (!Describe(absolute, info)) {
            info.kind = ItemKind::System;  // unknown: never moved, still an obstacle
            info.id = L"?" + std::to_wstring(unknown++);
        }
        if (info.id[0] != L'?') known[key] = info;
        info.pos = {int(p.x + origin.x), int(p.y + origin.y)};
        out.icons.push_back(std::move(info));
        m_pidls.push_back(std::move(pidl));
    }
    m_known.swap(known);  // forgets icons that are gone

    // Positions are in real pixels and the icon size is for 100% scaling. The spacing is in real pixels
    // too, except that Windows 11 keeps reporting it for the scaling Explorer started with: then the
    // desktop window still claims that scaling. Icons on the snap grid settle which reading is right.
    const int shown = DpiAt(PrimaryWorkArea()), claimed = static_cast<int>(GetDpiForWindow(m_list));
    auto cell = [&](int raw, bool horizontal) {
        const int scaled = claimed > 0 ? MulDiv(raw, shown, claimed) : raw;
        if (!out.grid.snap || scaled == raw) return scaled;
        std::vector<int> at;
        for (const IconInfo& i : out.icons) at.push_back(horizontal ? i.pos.x : i.pos.y);
        // Row height does not grow quite in step with the scaling, so look a little around the estimate.
        std::vector<int> candidates{scaled};
        for (int k = 1; k <= 8; ++k) { candidates.push_back(scaled - k); candidates.push_back(scaled + k); }
        candidates.push_back(raw);
        return FitSpacing(candidates, at);
    };
    out.grid.cellW = cell(spacing.x, true);
    out.grid.cellH = cell(spacing.y, false);
    out.grid.iconOffset = {std::max(0, (out.grid.cellW - MulDiv(size, shown, 96)) / 2), 2};
    return true;
}

bool DesktopView::SetAutoArrange(bool on) {
    const DWORD want = on ? DWORD(FWF_AUTOARRANGE) : 0;
    if (!m_view || FAILED(m_view->SetCurrentFolderFlags(FWF_AUTOARRANGE, want))) return false;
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
    return SUCCEEDED(m_view->SelectAndPositionItems(static_cast<UINT>(ids.size()), ids.data(), pts.data(), SVSI_POSITIONITEM));
}
