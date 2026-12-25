#pragma once
#include "win.h"

HFONT CreateTitleFont(int dpi);
void PaintZoneBody(HDC dc, const RECT& r, COLORREF color);
void PaintZoneTitle(HDC dc, const RECT& r, COLORREF color, const std::wstring& name, int dpi);
