// Monitor geometry and DPI helpers.
#pragma once
#include "win.h"
#include "desktop_ops.h"

Box  VirtualScreen();
Box  PrimaryWorkArea();
// Position, work area and DPI of every monitor; differs whenever zones need to be redrawn.
std::vector<int> ScreenLayout();
// Work area of the monitor showing most of the box (nearest one when it is off screen).
Box  WorkAreaOf(const Box& r);
int  DpiAt(const Box& r);
int  Scale(int v, int dpi);
// Moves the box onto the nearest monitor when no part of it is visible.
Box  BringOnScreen(const Box& r);
std::vector<Zone> BringOnScreen(std::vector<Zone> zones);
// Area of a zone icons may use: below the title, inside the border.
Box  ContentRect(const Box& zone);
int  TitleHeight(int dpi);
ScreenInfo MakeScreenInfo();
bool SystemUsesTraditionalChinese();
