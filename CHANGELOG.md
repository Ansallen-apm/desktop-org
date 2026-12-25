# 版本紀錄 / Changelog

## 2.0.0

依新的規格（`docs/SPEC.md`）全部重寫。

**新功能與改變**

- 區塊顯示在桌面圖示**後方**，半透明、不攔截滑鼠；框選、拖放、右鍵選單照常運作。
- 新增**編輯模式**（`Ctrl+Shift+E`）：建立、移動、縮放區塊，設定名稱、顏色與規則。`Enter` 套用、`Esc` 放棄。
- 只在選擇「立即歸類」時移動圖示，並可**復原上次歸類**。
- 規則可用副檔名、資料夾、捷徑；Windows 隱藏副檔名時也能正確判斷。同一規則只能屬於一個區塊。
- 區塊放不下的圖示留在原位並提示數量。
- 移動區塊時，裡面的圖示跟著移動。
- 支援多螢幕與每個螢幕各自的縮放比例（100%–175% 已測試）。
- 新增「開機自動啟動」、繁體中文介面、「複製診斷資訊」。
- 移除：拖曳學習、啟動時自動歸類、雙擊桌面切換顯示。

**修正**

- 1.0 存檔時會清空所有規則。
- Explorer 重新啟動後區塊失效。
- 含非英文字元的檔名、縮放比例不是 100% 時的位置錯誤、可重複執行多個程式。

**從 1.0 升級**

直接執行新版即可。舊的 `config.ini` 會先備份為 `config.ini.v1.bak`，區塊的位置、顏色、名稱會保留；已被 1.0 清空的規則無法救回，需重新設定。

**已知限制**

- 程式沒有數位簽章，第一次執行時 Windows SmartScreen 可能出現警告。
- 只提供 64 位元版本，需要 Windows 10 或 11。
- 200% 以上的縮放與實體多螢幕尚未在真實硬體上完整驗證。
- 不支援由右至左語言的 Windows。

---

Rewritten from scratch. Zones now sit behind the desktop icons; a new edit mode (`Ctrl+Shift+E`) creates and arranges them; icons move only on "Sort now", which can be undone; rules take extensions, folders and shortcuts; multiple monitors with different scaling are supported; start with Windows, Traditional Chinese interface and "Copy diagnostic info" were added. Drag learning, sorting at startup and the desktop double-click toggle were removed. Fixes the 1.0 bug that erased all rules on save; a 1.0 `config.ini` is backed up to `config.ini.v1.bak` and upgraded. The program is unsigned (SmartScreen may warn), 64-bit only, for Windows 10 and 11.
