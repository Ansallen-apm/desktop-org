#pragma once
#include "win.h"

HFONT CreateTitleFont(int dpi);
// 32-bit premultiplied bitmap of a translucent zone with border and title, for UpdateLayeredWindow.
HBITMAP RenderZone(const Zone& z, int dpi);
