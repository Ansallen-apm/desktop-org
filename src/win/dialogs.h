#pragma once
#include "win.h"

bool AskName(HWND owner, std::wstring& name);
bool AskColor(HWND owner, std::uint32_t& color);
bool AskRules(HWND owner, const std::wstring& zoneName, std::vector<std::wstring>& rules);
std::wstring RuleLabel(const std::wstring& rule);  // text shown to the user
