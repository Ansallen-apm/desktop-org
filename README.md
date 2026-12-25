# DesktopOrg

[繁體中文](#繁體中文) | [English](#english)


![DesktopOrg](docs/preview.jpg)

*自動測試在 Windows 上擷取的畫面 / captured by the automated test on Windows*

## 繁體中文

DesktopOrg 在 Windows 桌面圖示後方顯示半透明的區塊，並依您設定的規則，把圖示排進對應區塊。只移動圖示的位置，不會搬移、改名或刪除任何檔案。

### 功能

- **依規則歸類**：可用副檔名、資料夾和捷徑設定規則。Windows 隱藏副檔名時也能正確判斷。
- **只在您要求時動作**：選擇「立即歸類」才會移動圖示，新檔案不會自行跑位。
- **復原**：可還原上次歸類前的圖示位置。
- **不干擾桌面**：區塊在圖示後方，框選、拖放和右鍵選單照常運作。
- **本機執行**：不連網，也不需要系統管理員權限。

### 使用方式

執行 `DesktopOrg.exe` 後，在工作列通知區域的圖示上按右鍵。

| 操作 | 方法 |
|---|---|
| 歸類 | 選單「立即歸類」 |
| 復原 | 選單「復原上次歸類」 |
| 編輯區塊 | 選單「編輯區塊」或 `Ctrl+Shift+E` |
| 顯示或隱藏區塊 | 雙擊通知區域圖示，或 `Ctrl+Shift+D` |

在編輯模式中：

- 在空白處拖曳可建立區塊。
- 拖曳區塊可移動，裡面的圖示會跟著移動；拖曳邊緣可縮放。桌面開啟「將圖示貼齊格線」時，有圖示的區塊會一格一格移動。
- 按右鍵可編輯規則、名稱、顏色或刪除；雙擊可直接編輯規則。
- `Enter` 套用並存檔，`Esc` 放棄這次的所有變更。

區塊放不下的圖示會留在原位，並顯示數量。設定檔位於 `%APPDATA%\DesktopOrg\config.ini`。

介面語言跟隨 Windows 的顯示語言（繁體中文或英文）。若要指定，可設定環境變數 `DESKTOPORG_LANG` 為 `zh-TW` 或 `en`。

## English

DesktopOrg shows translucent zones behind your Windows desktop icons and arranges the icons into them by your rules. It only moves icons on the desktop; files are never moved, renamed or deleted.

### Features

- **Sort by rule**: file extensions, folders and shortcuts, even when Windows hides extensions.
- **Only when you ask**: icons move when you choose "Sort now", never by themselves.
- **Undo**: put icons back where they were before the last sort.
- **Out of the way**: zones sit behind the icons, so selecting, dragging and right-clicking work as usual.
- **Local**: no network access and no administrator rights.

### Usage

Run `DesktopOrg.exe`, then right-click its icon in the notification area.

| Action | How |
|---|---|
| Sort | "Sort now" |
| Undo | "Undo last sort" |
| Edit zones | "Edit zones" or `Ctrl+Shift+E` |
| Show or hide zones | Double-click the notification icon, or `Ctrl+Shift+D` |

In edit mode:

- Drag on empty space to add a zone.
- Drag a zone to move it together with its icons, or drag its edge to resize it. With "Align icons to grid" on, a zone that holds icons moves by whole cells.
- Right-click for rules, name, color and delete; double-click opens the rules.
- `Enter` applies and saves, `Esc` discards everything.

Icons that do not fit stay where they are and are counted in the result. Settings are stored in `%APPDATA%\DesktopOrg\config.ini`.

The interface follows the Windows display language (Traditional Chinese or English). To choose, set the environment variable `DESKTOPORG_LANG` to `zh-TW` or `en`.

## 效能 / Performance

在 GitHub Actions 的 Windows Server 2022／2025 主機上量測（每次 CI 都會重新量測，數字會隨主機略有變動）：

| 項目 | 數值 |
|---|---|
| 啟動到區塊顯示 | 約 0.11–0.14 秒 |
| 閒置時記憶體（working set） | 約 8–9 MB |
| 閒置時 CPU | 幾乎為 0（整段約 3 分鐘的測試，含所有操作，共用 0.3–0.5 秒） |
| 歸類 15 個圖示 | 約 15–20 毫秒 |
| 歸類 300 個圖示 | 約 60–85 毫秒 |

Measured on GitHub Actions Windows Server 2022/2025 runners: about 0.11–0.14 s from launch to zones on screen, 8–9 MB working set and practically no CPU while idle, 15–20 ms to sort 15 icons and 60–85 ms to sort 300.

## 編譯 / Build

需要 Windows 10 以上，以及含 C++ 工具的 Visual Studio 2022。Requires Windows 10 or later and Visual Studio 2022 with C++ tools.

```powershell
.\build.ps1 -Release
```

- `src/core`：不依賴 Windows 的邏輯，可在任何平台測試 / platform-independent logic
- `src/win`：Windows 介面 / Windows code
- `tests/desktop_check.cpp`：在真正的桌面上操作程式，會更動桌面檔案，只供 CI 使用 / drives the real desktop, for CI only

- `tests/core`：核心單元測試，Linux 也能執行 / core unit tests, also run on Linux

規格與設計決策見 [docs/SPEC.md](docs/SPEC.md)，實機測試清單見 [docs/MANUAL_TESTS.md](docs/MANUAL_TESTS.md)。

## License

[MIT](LICENSE)
