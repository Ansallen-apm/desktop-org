#include "ui_text.h"

static bool g_zh = false;

static const struct { const wchar_t *en, *zh; } kText[] = {
    {L"&Sort now", L"立即歸類(&S)"},
    {L"&Undo last sort", L"復原上次歸類(&U)"},
    {L"&Edit zones\tCtrl+Shift+E", L"編輯區塊(&E)\tCtrl+Shift+E"},
    {L"&Hide zones\tCtrl+Shift+D", L"隱藏區塊(&H)\tCtrl+Shift+D"},
    {L"S&how zones\tCtrl+Shift+D", L"顯示區塊(&H)\tCtrl+Shift+D"},
    {L"Start with &Windows", L"開機自動啟動(&W)"},
    {L"Copy &diagnostic info", L"複製診斷資訊(&D)"},
    {L"E&xit", L"結束(&X)"},

    {L"Re&name...", L"重新命名(&N)..."},
    {L"&Color...", L"變更顏色(&C)..."},
    {L"&Rules...", L"編輯規則(&R)..."},
    {L"&Delete", L"刪除區塊(&D)"},

    {L"Drag on empty space to add a zone. Drag a zone to move it, or its edge to resize. Right-click for options.",
     L"在空白處拖曳可建立區塊；拖曳區塊可移動，拖曳邊緣可縮放；按右鍵可設定。"},
    {L"Done", L"完成"},
    {L"Cancel", L"取消"},
    {L"OK", L"確定"},

    {L"Zone name", L"區塊名稱"},
    {L"Name:", L"名稱："},
    {L"New zone", L"新區塊"},

    {L"Rules for \"{0}\"", L"「{0}」的規則"},
    {L"File extensions, separated by commas (for example .pdf, .jpg):", L"副檔名，以逗號分隔（例如 .pdf, .jpg）："},
    {L"Folders", L"資料夾"},
    {L"Shortcuts", L"捷徑"},
    {L"These are not valid extensions:\n{0}", L"以下不是有效的副檔名：\n{0}"},
    {L"Another zone already has these rules:\n\n{0}\n\nMove them to this zone?",
     L"以下規則已屬於其他區塊：\n\n{0}\n\n要移到這個區塊嗎？"},

    {L"Sorted {0} icon(s).", L"已歸類 {0} 個圖示。"},
    {L"No icon matches your rules.", L"沒有符合規則的圖示。"},
    {L"{1} did not fit in \"{0}\".", L"「{0}」尚有 {1} 個放不下。"},
    {L"Could not access the desktop icons. Please try again.", L"無法存取桌面圖示，請再試一次。"},
    {L"Windows placed some icons elsewhere.", L"有部分圖示被 Windows 放到其他位置。"},
    {L"\"Auto arrange icons\" is on, so Windows will not keep icons in zones.\n\nTurn it off and continue?",
     L"桌面已開啟「自動排列圖示」，圖示無法固定在區塊內。\n\n要關閉它並繼續嗎？"},

    {L"Restored {0} icon(s).", L"已還原 {0} 個圖示。"},
    {L"Could not restore the icons. Please try again.", L"無法還原圖示，請再試一次。"},
    {L"\"Auto arrange icons\" is on, so the icons cannot be put back. Turn it off (right-click the desktop > View) and try again.",
     L"「自動排列圖示」已開啟，無法還原圖示位置。請在桌面按右鍵 >「檢視」中關閉後再試一次。"},
    {L"\"Auto arrange icons\" is on, so the icons were not moved with their zone.",
     L"桌面已開啟「自動排列圖示」，因此圖示沒有跟著區塊移動。"},
    {L"The zone moved, but its icons could not be moved.", L"區塊已移動，但無法移動其中的圖示。"},

    {L"Could not save your zones to:\n{0}\n\nThe changes will be lost when DesktopOrg closes.",
     L"無法將區塊設定儲存到：\n{0}\n\n結束程式後，這次的變更會遺失。"},
    {L"The settings file could not be read, so the default zones are shown.\nA copy of the old file was kept at:\n{0}",
     L"無法讀取設定檔，已改用預設區塊。\n原檔案的備份位於：\n{0}"},
    {L"The settings file is in use or cannot be opened, so the default zones are shown:\n{0}\n\nIt was left untouched. Changes will not be saved until DesktopOrg is started again.",
     L"設定檔正被其他程式使用或無法開啟，因此顯示預設區塊：\n{0}\n\n設定檔未被更動。重新啟動 DesktopOrg 之前，變更不會儲存。"},
    {L"{0} zone(s) in the settings file could not be read and were left out. A copy of the file was kept at:\n{1}",
     L"設定檔中有 {0} 個區塊無法讀取，已略過。原檔案的備份位於：\n{1}"},
    {L"Your settings were upgraded. The old file was kept at:\n{0}", L"設定已升級，舊檔案的備份位於：\n{0}"},
    {L"An error in the previous version erased your sorting rules. Please choose \"Edit zones\" and set them again.",
     L"舊版程式的錯誤清空了歸類規則，請選擇「編輯區塊」重新設定。"},

    {L"DesktopOrg is already running. Look for its icon in the notification area.", L"DesktopOrg 已在執行，請查看工作列通知區域的圖示。"},
    {L"{0} is used by another program. You can still use the tray menu.", L"{0} 已被其他程式使用，您仍可使用系統匣選單。"},
    {L"Zones could not be placed behind the icons, so they are shown over them.", L"無法將區塊放在圖示後方，已改為顯示在圖示上方。"},
    {L"Could not change the startup setting.", L"無法變更開機啟動設定。"},
    {L"DesktopOrg could not start.", L"DesktopOrg 無法啟動。"},
    {L"Diagnostic info copied. Paste it into your problem report. It contains no file or zone names.",
     L"已複製診斷資訊，請貼到問題回報中。內容不含檔案名稱與區塊名稱。"},

    {L"Documents", L"文件"},
    {L"Media", L"媒體"},
    {L"Folders", L"資料夾"},
    {L"Shortcuts", L"捷徑"},
};
static_assert(sizeof(kText) / sizeof(kText[0]) == static_cast<size_t>(S::Count), "text table out of step with enum S");

const wchar_t* T(S id) {
    const auto& t = kText[static_cast<size_t>(id)];
    return g_zh ? t.zh : t.en;
}

void SetChinese(bool on) { g_zh = on; }

std::wstring Format(S id, std::initializer_list<std::wstring> args) {
    std::wstring out;
    for (const wchar_t* p = T(id); *p;) {
        if (p[0] == L'{' && p[1] >= L'0' && p[1] <= L'9' && p[2] == L'}' && size_t(p[1] - L'0') < args.size()) {
            out += args.begin()[p[1] - L'0'];
            p += 3;
        } else {
            out += *p++;
        }
    }
    return out;
}
