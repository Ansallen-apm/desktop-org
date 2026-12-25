#pragma once
#include "win.h"

bool AskName(HWND owner, std::wstring& name);
bool AskColor(HWND owner, std::uint32_t& color);
bool AskRules(HWND owner, const std::wstring& zoneName, std::vector<std::wstring>& rules);
std::wstring RuleLabel(const std::wstring& rule);  // text shown to the user
// A message box on the monitor with the mouse pointer, for owners that span several monitors.
int  MessageAtCursor(HWND owner, const std::wstring& text, UINT flags);
