#include "zone_painter.h"
#include "screen.h"
#include <algorithm>

static const int kFillAlpha = 110, kBorderAlpha = 200;

HFONT CreateTitleFont(int dpi) {
    return CreateFontW(-Scale(15, dpi), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

static HBITMAP CreateDib(int w, int h, DWORD*& bits) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* p = nullptr;
    HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &p, nullptr, 0);
    bits = static_cast<DWORD*>(p);
    return bmp;
}

static DWORD Premultiplied(int r, int g, int b, int a) {
    return DWORD(a) << 24 | DWORD(r * a / 255) << 16 | DWORD(g * a / 255) << 8 | DWORD(b * a / 255);
}

HBITMAP RenderZone(const Zone& z, int dpi) {
    const int w = z.rect.Width(), h = z.rect.Height();
    DWORD *px = nullptr, *mask = nullptr;
    HBITMAP bmp = CreateDib(w, h, px);
    if (!bmp) return nullptr;

    const DWORD fill = Premultiplied(GetRValue(z.color), GetGValue(z.color), GetBValue(z.color), kFillAlpha);
    const DWORD border = Premultiplied(255, 255, 255, kBorderAlpha);
    const int bw = std::max(1, Scale(1, dpi));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            px[size_t(y) * w + x] = (x < bw || y < bw || x >= w - bw || y >= h - bw) ? border : fill;

    // GDI text has no alpha: draw it white on black and use the brightness as coverage.
    const int th = std::min(TitleHeight(dpi), h);
    HBITMAP maskBmp = CreateDib(w, th, mask);
    if (maskBmp) {
        HDC dc = CreateCompatibleDC(nullptr);
        HGDIOBJ oldBmp = SelectObject(dc, maskBmp);
        HFONT font = CreateTitleFont(dpi);
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT r{Scale(8, dpi), 0, w - Scale(8, dpi), th};
        DrawTextW(dc, z.name.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        GdiFlush();
        for (size_t i = 0; i < size_t(w) * th; ++i) {
            DWORD cover = mask[i] >> 8 & 0xFF;
            if (!cover) continue;
            DWORD out = 0;
            for (int s = 0; s < 32; s += 8) out |= (cover + (px[i] >> s & 0xFF) * (255 - cover) / 255) << s;
            px[i] = out;
        }
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBmp);
        DeleteObject(font);
        DeleteDC(dc);
        DeleteObject(maskBmp);
    }
    return bmp;
}
