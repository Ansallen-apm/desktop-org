#include "dialogs.h"
#include "resource.h"
#include "rules.h"
#include "ui_text.h"
#include <commdlg.h>
#include <algorithm>

static std::wstring GetText(HWND dlg, int id) {
    HWND h = GetDlgItem(dlg, id);
    std::wstring s(GetWindowTextLengthW(h) + 1, L'\0');
    s.resize(GetWindowTextW(h, &s[0], int(s.size())));
    return s;
}

// The owner covers all monitors, so place the dialog on the one with the cursor.
static void CenterAtCursor(HWND dlg) {
    POINT p;
    GetCursorPos(&p);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    // Move first: arriving on a monitor with another DPI changes the dialog's size.
    SetWindowPos(dlg, nullptr, mi.rcWork.left, mi.rcWork.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT r;
    GetWindowRect(dlg, &r);
    SetWindowPos(dlg, nullptr, (mi.rcWork.left + mi.rcWork.right - (r.right - r.left)) / 2,
                 (mi.rcWork.top + mi.rcWork.bottom - (r.bottom - r.top)) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

// Message boxes and the colour dialog centre on their owner, which here spans every monitor.
static thread_local HHOOK g_placeHook = nullptr;
static LRESULT CALLBACK PlaceHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HCBT_ACTIVATE && g_placeHook) {
        HHOOK hook = g_placeHook;
        g_placeHook = nullptr;
        UnhookWindowsHookEx(hook);
        CenterAtCursor(reinterpret_cast<HWND>(wp));
        return 0;
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
static void PlaceNextDialogAtCursor() {
    if (!g_placeHook) g_placeHook = SetWindowsHookExW(WH_CBT, PlaceHook, nullptr, GetCurrentThreadId());
}
static void StopPlacing() {
    if (g_placeHook) { UnhookWindowsHookEx(g_placeHook); g_placeHook = nullptr; }
}

int MessageAtCursor(HWND owner, const std::wstring& text, UINT flags) {
    PlaceNextDialogAtCursor();
    int r = MessageBoxW(owner, text.c_str(), L"DesktopOrg", flags);
    StopPlacing();
    return r;
}

static void SetCommonTexts(HWND dlg, const std::wstring& title, S prompt) {
    SetWindowTextW(dlg, title.c_str());
    SetDlgItemTextW(dlg, IDC_PROMPT, T(prompt));
    SetDlgItemTextW(dlg, IDOK, T(S::Ok));
    SetDlgItemTextW(dlg, IDCANCEL, T(S::Cancel));
    CenterAtCursor(dlg);
}

static INT_PTR CALLBACK NameProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(dlg, DWLP_USER, lp);
        SetCommonTexts(dlg, T(S::NameTitle), S::NamePrompt);
        SendDlgItemMessageW(dlg, IDC_TEXT, EM_LIMITTEXT, 100, 0);
        SetDlgItemTextW(dlg, IDC_TEXT, reinterpret_cast<std::wstring*>(lp)->c_str());
        return TRUE;  // focus goes to the edit box, which selects its text
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        std::wstring s = Trim(GetText(dlg, IDC_TEXT));
        if (s.empty()) { MessageBeep(MB_ICONWARNING); return TRUE; }
        *reinterpret_cast<std::wstring*>(GetWindowLongPtrW(dlg, DWLP_USER)) = s;
        EndDialog(dlg, 1);
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dlg, 0); return TRUE; }
    return FALSE;
}

bool AskName(HWND owner, std::wstring& name) {
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_NAME), owner, NameProc,
                           reinterpret_cast<LPARAM>(&name)) == 1;
}

struct RulesData { const std::wstring& name; std::vector<std::wstring>& rules; };

static INT_PTR CALLBACK RulesProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        auto* d = reinterpret_cast<RulesData*>(lp);
        SetWindowLongPtrW(dlg, DWLP_USER, lp);
        SetCommonTexts(dlg, Format(S::RulesTitle, {d->name}), S::RulesPrompt);
        SetDlgItemTextW(dlg, IDC_FOLDER, T(S::RulesFolder));
        SetDlgItemTextW(dlg, IDC_SHORTCUT, T(S::RulesShortcut));
        std::vector<std::wstring> ext;
        for (const auto& r : d->rules) {
            if (r == kFolderRule) CheckDlgButton(dlg, IDC_FOLDER, BST_CHECKED);
            else if (r == kShortcutRule) CheckDlgButton(dlg, IDC_SHORTCUT, BST_CHECKED);
            else ext.push_back(r);
        }
        SetDlgItemTextW(dlg, IDC_TEXT, JoinRules(ext).c_str());
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        std::vector<std::wstring> bad, rules = ParseRules(GetText(dlg, IDC_TEXT), &bad);
        if (!bad.empty()) {
            MessageBoxW(dlg, Format(S::RulesInvalid, {JoinRules(bad)}).c_str(), L"DesktopOrg", MB_ICONWARNING);
            SetFocus(GetDlgItem(dlg, IDC_TEXT));
            return TRUE;
        }
        auto toggle = [&](int id, const wchar_t* rule) {
            rules.erase(std::remove(rules.begin(), rules.end(), rule), rules.end());
            if (IsDlgButtonChecked(dlg, id) == BST_CHECKED) rules.push_back(rule);
        };
        toggle(IDC_FOLDER, kFolderRule);
        toggle(IDC_SHORTCUT, kShortcutRule);
        reinterpret_cast<RulesData*>(GetWindowLongPtrW(dlg, DWLP_USER))->rules = rules;
        EndDialog(dlg, 1);
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dlg, 0); return TRUE; }
    return FALSE;
}

bool AskRules(HWND owner, const std::wstring& zoneName, std::vector<std::wstring>& rules) {
    RulesData d{zoneName, rules};
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_RULES), owner, RulesProc,
                           reinterpret_cast<LPARAM>(&d)) == 1;
}

bool AskColor(HWND owner, std::uint32_t& color) {
    static COLORREF custom[16] = {};
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.lpCustColors = custom;
    cc.rgbResult = color;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    PlaceNextDialogAtCursor();
    const bool chosen = ChooseColorW(&cc) != 0;
    StopPlacing();
    if (!chosen) return false;
    color = cc.rgbResult;
    return true;
}

std::wstring RuleLabel(const std::wstring& rule) {
    if (rule == kFolderRule) return T(S::FolderWord);
    if (rule == kShortcutRule) return T(S::ShortcutWord);
    return rule;
}
