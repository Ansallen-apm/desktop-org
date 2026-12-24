// Reads and positions desktop icons through Explorer's own folder view.
#pragma once
#include "win.h"
#include "sort_planner.h"
#include <shlobj.h>
#include <memory>

struct PidlFree { void operator()(ITEMIDLIST_RELATIVE* p) const { CoTaskMemFree(p); } };
using PidlPtr = std::unique_ptr<ITEMIDLIST_RELATIVE, PidlFree>;

struct DesktopIcons {
    std::vector<IconInfo> icons;  // icons[i] belongs to pidls[i]
    std::vector<PidlPtr>  pidls;
    GridMetrics           grid;
    bool                  autoArrange = false;
};

// Cheap to create. Make a new one per operation so an Explorer restart cannot leave a stale connection.
class DesktopView {
public:
    bool Connect();
    bool Read(DesktopIcons& out) const;
    bool SetAutoArrange(bool on) const;
    bool Position(const DesktopIcons& d, const std::vector<IconMove>& moves) const;
    HWND ListWindow() const { return m_list; }

private:
    ComPtr<IFolderView2> m_view;
    HWND m_list = nullptr;
};
