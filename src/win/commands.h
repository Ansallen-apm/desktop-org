// Command IDs handled by the main window; also used by tests/desktop_check.cpp to drive the program.
#pragma once
static const wchar_t kMainClass[] = L"DesktopOrgMain";
enum Command { CmdSort = 100, CmdUndo, CmdEdit, CmdToggle, CmdAutostart, CmdExit, CmdDiagnostics };
