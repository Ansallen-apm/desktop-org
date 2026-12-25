// Sorting rules. A rule is ".ext", kFolderRule or kShortcutRule.
#pragma once
#include "model.h"

extern const wchar_t* const kFolderRule;    // "<folder>"
extern const wchar_t* const kShortcutRule;  // "<shortcut>"

enum class ItemKind { System, Folder, File };  // System = Recycle Bin, This PC, ...

std::wstring ToLower(std::wstring s);
std::wstring Trim(const std::wstring& s);

// Lower-case extension including the dot, or "" when there is none.
std::wstring GetExtension(const std::wstring& fileName);
bool IsShortcutExtension(const std::wstring& ext);

// Splits on commas, semicolons (half or full width) and whitespace; adds the leading dot, lower-cases
// and removes duplicates. Unusable pieces are reported through `invalid` when given.
std::vector<std::wstring> ParseRules(const std::wstring& text, std::vector<std::wstring>* invalid = nullptr);
std::wstring JoinRules(const std::vector<std::wstring>& rules);

// Index of the first zone owning the rule, or -1.
int FindRuleOwner(const std::vector<Zone>& zones, const std::wstring& rule);
// Index of the zone an item belongs to, or -1.
int FindTargetZone(const std::vector<Zone>& zones, ItemKind kind, const std::wstring& fileName);
