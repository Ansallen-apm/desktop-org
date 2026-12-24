// Monitor geometry and DPI helpers.
#pragma once
#include "win.h"

Box  VirtualScreen();
Box  PrimaryWorkArea();
int  DpiAt(const Box& r);
int  Scale(int v, int dpi);
// Moves the box onto the nearest monitor when no part of it is visible.
Box  BringOnScreen(const Box& r);
std::vector<Zone> BringOnScreen(std::vector<Zone> zones);
// Area of a zone icons may use: below the title, inside the border.
Box  ContentRect(const Box& zone);
int  TitleHeight(int dpi);
