// UI text in English and Traditional Chinese. (Not named strings.h: that would hide the system header.)
#pragma once
#include <initializer_list>
#include <string>

enum class S {
    MenuSort, MenuUndo, MenuEdit, MenuHide, MenuShow, MenuAutostart, MenuDiagnostics, MenuExit,
    ZoneRename, ZoneColor, ZoneRules, ZoneDelete,
    EditHint, Done, Cancel, Ok,
    NameTitle, NamePrompt, NewZone,
    RulesTitle, RulesPrompt, RulesFolder, RulesShortcut, RulesInvalid, RulesConflict,
    SortDone, SortNothing, SortOverflow, SortFailed, SortPartial, AutoArrangeAsk,
    UndoDone, UndoFailed, UndoAutoArrange, MoveSkipped, MoveFailed,
    SaveFailed, ConfigCorrupt, ConfigUnreadable, ConfigPartial, ConfigUpgraded, ConfigRulesLost,
    AlreadyRunning, HotkeyBusy, BackdropFallback, AutostartFailed, StartFailed, DiagnosticsCopied,
    DefaultDocs, DefaultMedia, FolderWord, ShortcutWord,
    Count
};

const wchar_t* T(S id);
void SetChinese(bool on);
// Replaces {0}, {1}, ... with the arguments.
std::wstring Format(S id, std::initializer_list<std::wstring> args);
