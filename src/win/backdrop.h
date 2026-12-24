// Shows zones between the wallpaper and the desktop icons.
#pragma once
#include "win.h"

class Backdrop {
public:
    ~Backdrop() { Clear(); }

    // Recreates the zone windows. False when they could not be created at all.
    bool Show(const std::vector<Zone>& zones);
    void Clear();
    // False after Explorer restarted or rebuilt its desktop windows; call Show again.
    bool IsAlive() const;
    // True when the zones had to be placed over the icons instead.
    bool UsesFallback() const { return m_fallback; }

private:
    std::vector<HWND> m_windows;
    HWND m_parent = nullptr, m_iconView = nullptr;
    bool m_fallback = false;
};
