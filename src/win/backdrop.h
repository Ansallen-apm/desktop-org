// Shows zones between the wallpaper and the desktop icons.
#pragma once
#include "win.h"

class Backdrop {
public:
    ~Backdrop() { Clear(); }

    // Recreates the zone windows. False when they could not be created at all.
    // behindIcons = false forces the fallback placement over the icons (used by tests).
    bool Show(const std::vector<Zone>& zones, bool behindIcons = true);
    void Clear();
    // False after Explorer restarted or rebuilt its desktop windows; call Show again.
    bool IsAlive() const;
    // True when the zones had to be placed over the icons instead.
    bool UsesFallback() const { return m_fallback; }
    // True when the zones are over the icons but could now go behind them (Explorer finished starting).
    bool CanLeaveFallback() const;

private:
    std::vector<HWND> m_windows;
    HWND m_parent = nullptr, m_iconView = nullptr;
    bool m_fallback = false;
};
