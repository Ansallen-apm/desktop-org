// "Start with Windows" for the current user only (HKCU Run key).
#pragma once
bool IsAutostartOn(const wchar_t* valueName = L"DesktopOrg");
bool SetAutostart(bool on, const wchar_t* valueName = L"DesktopOrg");
