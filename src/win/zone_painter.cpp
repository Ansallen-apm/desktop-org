#include "zone_painter.h"
#include "screen.h"

HFONT CreateTitleFont(int dpi) {
    return CreateFontW(-Scale(15, dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

static void Fill(HDC dc, const RECT& r, COLORREF color) {
    HBRUSH b = CreateSolidBrush(color);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

void PaintZoneBody(HDC dc, const RECT& r, COLORREF color) {
    Fill(dc, r, color);
    FrameRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
}

void PaintZoneTitle(HDC dc, const RECT& r, COLORREF color, const std::wstring& name, int dpi) {
    // Darker than the body so white text stays readable on any zone color.
    Fill(dc, r, RGB(GetRValue(color) * 6 / 10, GetGValue(color) * 6 / 10, GetBValue(color) * 6 / 10));
    HFONT font = CreateTitleFont(dpi);
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT t{r.left + Scale(8, dpi), r.top, r.right - Scale(8, dpi), r.bottom};
    DrawTextW(dc, name.c_str(), -1, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}
