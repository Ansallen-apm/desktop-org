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

### 下載與安裝

1. 到 [Releases](../../releases) 下載 `DesktopOrg-<版本>-win-x64.zip` 並解壓縮到任意資料夾。需要 64 位元的 Windows 10 或 11。
2. 執行 `DesktopOrg.exe`。不需要安裝，也不需要系統管理員權限。
3. 程式沒有數位簽章，第一次執行時 Windows 可能顯示「Windows 已保護您的電腦」；選「其他資訊」>「仍要執行」。可用壓縮檔旁的 `.sha256` 檔核對下載內容。

**移除**：在選單取消「開機自動啟動」並結束程式，然後刪除 `DesktopOrg.exe` 與 `%APPDATA%\DesktopOrg` 資料夾。程式不會留下其他東西；桌面圖示維持在最後的位置。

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

### 遇到問題時

| 狀況 | 處理方式 |
|---|---|
| 歸類後圖示位置不對 | 選「復原上次歸類」即可還原 |
| 出現「自動排列圖示已開啟」的詢問 | 開啟自動排列時 Windows 不允許指定圖示位置；選「是」會關閉它再歸類 |
| 區塊蓋在圖示上而不是在後方 | 通常是 Explorer 還在啟動，數秒後會自動修正；持續發生請回報 |
| 快捷鍵沒有反應 | 可能被其他程式占用，請改用選單 |
| 區塊不見了 | 雙擊通知區域圖示，或按 `Ctrl+Shift+D` |

回報問題時，請在選單選「複製診斷資訊」，把內容貼到 [Issues](../../issues)。內容只有 Windows 版本、螢幕配置、圖示格線與區塊位置，不含檔案名稱與區塊名稱。

## English

DesktopOrg shows translucent zones behind your Windows desktop icons and arranges the icons into them by your rules. It only moves icons on the desktop; files are never moved, renamed or deleted.

### Features

- **Sort by rule**: file extensions, folders and shortcuts, even when Windows hides extensions.
- **Only when you ask**: icons move when you choose "Sort now", never by themselves.
- **Undo**: put icons back where they were before the last sort.
- **Out of the way**: zones sit behind the icons, so selecting, dragging and right-clicking work as usual.
- **Local**: no network access and no administrator rights.

### Download and install

1. Download `DesktopOrg-<version>-win-x64.zip` from [Releases](../../releases) and unzip it anywhere. Requires 64-bit Windows 10 or 11.
2. Run `DesktopOrg.exe`. There is no installer and no administrator rights are needed.
3. The program is not code-signed, so Windows may show "Windows protected your PC" the first time; choose "More info" > "Run anyway". The `.sha256` file next to the zip lets you verify the download.

**Uninstall**: turn off "Start with Windows" in the menu, exit, then delete `DesktopOrg.exe` and the `%APPDATA%\DesktopOrg` folder. Nothing else is left behind; icons stay where they last were.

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

### Troubleshooting

| Problem | What to do |
|---|---|
| Icons ended up in the wrong place | "Undo last sort" puts them back |
| Asked about "Auto arrange icons" | Windows does not allow placing icons while it is on; "Yes" turns it off and sorts |
| Zones cover the icons instead of sitting behind them | Usually Explorer is still starting and it corrects itself within seconds; please report it if it stays |
| A hotkey does nothing | Another program may own it; use the menu |
| Zones disappeared | Double-click the notification icon or press `Ctrl+Shift+D` |

When reporting a problem, choose "Copy diagnostic info" in the menu and paste it into [Issues](../../issues). It holds the Windows version, monitor layout, icon grid and zone positions, and no file or zone names.

## 效能 / Performance

在 GitHub Actions 的 Windows Server 2022／2025 主機上量測（每次 CI 都會重新量測，數字會隨主機變動）：

| 項目 | 數值 |
|---|---|
| 啟動到區塊顯示 | 約 0.13–0.14 秒 |
| 閒置時 CPU | 30 秒內量不到（0 毫秒） |
| 閒置時記憶體（working set） | 約 8–9 MB |
| 讀取桌面 | 每個圖示約 0.1–0.2 毫秒（300 個圖示約 40–60 毫秒） |
| 歸類，移動少量圖示 | 15 個圖示的桌面約 5–6 毫秒 |
| 歸類或復原，移動大量圖示 | 每移動一個圖示約 1–3 毫秒（移動 166 個約 0.5 秒） |
| 進入編輯模式 | 約 0.11 秒 |
| 編輯模式拖曳區塊 | 每次滑鼠移動約 1 毫秒 CPU |

時間幾乎都花在檔案總管：讀取時要逐一詢問每個圖示的位置（占讀取時間九成），移動時每個圖示由檔案總管各自處理（實測暫停桌面重繪也不會變快）。這兩項都是 Windows 介面的下限；程式本身的歸類計算在 300 個圖示時不到 1 毫秒。

Measured on GitHub Actions Windows Server 2022/2025 runners: about 0.13 s from launch to zones on screen; no measurable CPU and 8–9 MB while idle; reading the desktop costs 0.1–0.2 ms per icon (nine tenths of it is Explorer answering where each icon is); moving an icon costs 1–3 ms inside Explorer (holding back the desktop's redraw was measured and does not help); the sorting logic itself takes under 1 ms for 300 icons.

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
