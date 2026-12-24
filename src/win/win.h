#pragma once
#include <windows.h>
#include <windowsx.h>
#include "model.h"

inline RECT ToRect(const Box& b) { return {b.left, b.top, b.right, b.bottom}; }
inline Box  ToBox(const RECT& r) { return {int(r.left), int(r.top), int(r.right), int(r.bottom)}; }

// Releases a COM pointer on scope exit.
template <class T> struct ComPtr {
    T* p = nullptr;
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { Reset(); }
    void Reset() { if (p) { p->Release(); p = nullptr; } }
    T** operator&() { Reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};
