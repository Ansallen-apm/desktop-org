// Reads and positions desktop icons through Explorer's own folder view.
#pragma once
#include "win.h"
#include "desktop_ops.h"
#include <shlobj.h>
#include <map>
#include <memory>
#include <string>

struct PidlFree { void operator()(ITEMIDLIST_RELATIVE* p) const { CoTaskMemFree(p); } };
using PidlPtr = std::unique_ptr<ITEMIDLIST_RELATIVE, PidlFree>;

// Connect once per operation, so an Explorer restart cannot leave a stale connection. Keeping the
// object between operations keeps what it learned about each icon.
class DesktopView : public IconDesktop {
public:
    bool Connect();
    // Lets go of Explorer between operations; what was learned about the icons is kept.
    void Disconnect();
    bool Read(DesktopSnapshot& out) override;
    bool SetAutoArrange(bool on) override;
    bool Position(const std::vector<IconMove>& moves) override;
    bool Locate(const std::vector<int>& indices, std::vector<Pt>& at, std::vector<char>& found) override;
    HWND ListWindow() const { return m_list; }
    // Where the time of Read and Position goes, in milliseconds, added up while set. For measurements only.
    struct Profile { double enumerate = 0, locate = 0, describe = 0, grid = 0, position = 0; int items = 0, described = 0, reads = 0, positioned = 0; };
    Profile* profile = nullptr;
    IFolderView2* View() const { return m_view.p; }

private:
    ComPtr<IFolderView2> m_view;
    std::vector<PidlPtr> m_pidls;  // m_pidls[i] belongs to icons[i] of the latest Read
    HWND m_list = nullptr;
    // Name and kind of each icon by its item ID bytes: asking the shell again costs disk access.
    std::map<std::string, IconInfo> m_known;
};
