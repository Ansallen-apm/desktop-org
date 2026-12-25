// Platform-independent data types. Everything in src/core builds and tests on any OS.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

struct Pt { int x = 0, y = 0; };
inline bool operator==(Pt a, Pt b) { return a.x == b.x && a.y == b.y; }
inline bool operator!=(Pt a, Pt b) { return !(a == b); }

struct Box {
    int left = 0, top = 0, right = 0, bottom = 0;
    int  Width()  const { return right - left; }
    int  Height() const { return bottom - top; }
    bool Contains(Pt p) const { return p.x >= left && p.x < right && p.y >= top && p.y < bottom; }
    bool Contains(const Box& b) const {
        return b.left >= left && b.right <= right && b.top >= top && b.bottom <= bottom;
    }
    bool Intersects(const Box& b) const {
        return left < b.right && b.left < right && top < b.bottom && b.top < bottom;
    }
    // The common part; empty (zero size) when there is none.
    Box Clip(const Box& b) const {
        Box r{std::max(left, b.left), std::max(top, b.top), std::min(right, b.right), std::min(bottom, b.bottom)};
        if (r.right < r.left) r.right = r.left;
        if (r.bottom < r.top) r.bottom = r.top;
        return r;
    }
    Box Offset(int dx, int dy) const { return {left + dx, top + dy, right + dx, bottom + dy}; }
};
inline bool operator==(const Box& a, const Box& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

// Coordinates are physical screen pixels; color is 0x00BBGGRR (same as COLORREF).
struct Zone {
    Box                       rect;
    std::uint32_t             color = 0;
    std::wstring              name;
    std::vector<std::wstring> rules;  // normalized tokens, see rules.h
};
