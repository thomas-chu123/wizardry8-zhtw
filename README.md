# 《巫術 8》（Wizardry 8）繁體中文補丁

本專案提供《巫術 8》的台灣繁體中文補丁。Windows 版使用 Fan-Patch 1.28 build 6735，Steam macOS 原版可透過 Wine 直接啟動。

安裝過程不修改任何原版遊戲封裝檔（`DATA.SLF`／`ENG.SLF`），提供一鍵安裝與一鍵還原工具，並完全相容原本的英文存檔。

---

## 實機畫面預覽

![修道院開局與下方訊息紀錄框](docs/W8-zhtw-pic1.png)
*剛進入修道院的新開局戰鬥畫面：完整顯示下方繁體中文的戰鬥紀錄，英文與數字保留原版美術字型。*

![角色與裝備物品詳情介面](docs/W8-zhtw-pic2.png)
*中後期存檔的角色與裝備檢視畫面：角色屬性、背包欄位、道具名稱、法術效果與詳細說明皆已完整繁體中文化並自動換行。*

![NPC 對話與中英對照關鍵字清單](docs/W8-zhtw-pic3.png)
*NPC 對話畫面：上方對話氣泡與下方對話紀錄自動斷行，內文專有名詞採「中文 (English)」對照；右側關鍵字清單以「中文 原英文」雙語呈現並自動換行，下方輸入欄維持英文以確保對話判定與存檔 100% 相容。*

---

## Steam macOS 原版搭配 Wine（實驗性）

此路線使用 Steam Mac 安裝包內的 32 位元 `Wiz8.exe`。不需要 Fan-Patch、CFAgent 或 Remastered，也不會修改來源目錄。安裝工具只接受已核對的版本，SHA-256 為 `18a74ff61c65b8a2d4cfa11ffce82ad7fef022a94eaf0c2f217e479e981420d2`。其他 Steam 或 GOG 版本需另外驗證。

1. 先依照 Wine 的安裝說明設定環境，並以 Wine 執行 Steam 原版，確認 OpenGL、32 位元色彩可正常啟動。已測試的解析度是 1280×1024，音效為 Miles Fast 2D Positional Audio。
2. 下載[俐方體](https://github.com/ACh-K/Cubic-11)的 `Cubic_11.ttf`。
3. 從專案 Releases 下載 macOS 安裝 ZIP，解壓後執行 `install_steam.command`，依提示選擇 Steam 遊戲資料夾和字型。安裝器會先偵測 Wine；若找不到，會提供 Wine 官方 macOS 安裝說明。安裝器會建立獨立繁中副本，並在桌面建立啟動命令。遊戲副本目標路徑必須尚未存在。

若要從原始碼手動安裝，需準備 Python 3.10+、[LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases) 的 macOS 工具鏈（將 bin 加到 PATH，或用 `--compiler` 指定 i686-w64-mingw32-clang++ 完整路徑），並執行：

```bash
export WINEPREFIX="$HOME/Library/Application Support/Wine/Wizardry8"
src="$HOME/Library/Application Support/Steam/steamapps/common/Wizardry8/Wizardry 8.app/Contents/Resources/drive_c/Games/Wizardry 8"
dest="$WINEPREFIX/drive_c/Games/Wizardry 8 Vanilla ZHTW"
python3 tools/install_steam.py "$src" "$dest" --font "$HOME/Downloads/Cubic_11.ttf"
cd "$dest" || exit 1
wine Wiz8.exe /WINDOW
```

維護者可用 `python3 tools/make_macos_installer.py --version 1.0.2` 產生 `dist/Wizardry8-zhtw-macOS-v1.0.2.zip`。此命令使用 `build/srDD_ZHTW.dll`；若要先重編 DLL，需有 LLVM-MinGW 工具鏈。

`/WINDOW` 使用遊戲內建視窗模式，移除此參數可回到全螢幕。視窗預設為 640×480，不跟隨 `3DVideo.CFG`。搭配新版繁中 DLL，可在 `installer/launch_steam.command` 開頭修改 `WINDOW_SIZE="640x480"`，或執行 `W8_WINDOW_SIZE=800x600 wine Wiz8.exe /WINDOW` 單次放大。使用 4:3 尺寸，例如 800x600 或 1024x768。超出桌面工作區時會保留原尺寸。放大時請保留 `ScaleMouseCursor=1` 以換算滑鼠座標。

安裝程式會建立獨立副本，從原版封裝重建中文資源。副本的 `3DVideo.CFG` 首行為 `ZHTW`，讓遊戲載入 `Dll/srDD_ZHTW.dll`，再將顯示工作交給原版 OpenGL 驅動副本 `W8GL.dll`。若用 3DSetup 重新選擇 OpenGL，需手動將首行改回 `ZHTW` 才能繼續繪製中文。

### Apple Silicon 的讀檔崩潰修正

若 Wine 11.0 在啟動或讀檔時出現 `wow64cpu+0x1139`、`+0x123D`，讀取位址為 `00004ECD` 或 `00004DC9`，可使用 [WineHQ 60034 的 Rosetta 修正](https://bugs.winehq.org/attachment.cgi?id=81767)。這個方法只在 Apple Silicon、Wine Stable 11.0、現有 Wizardry8 環境測試過。

先關閉遊戲。將 LLVM-MinGW 的 bin 目錄加入 PATH，下載並解開 [Wine 11.0 原始碼](https://github.com/wine-mirror/wine/archive/refs/tags/wine-11.0.tar.gz) 到 `build/wine-wine-11.0`，將上述附件存為 `build/wine-81767.patch`。工具會檢查來源檔案與修正檔的 SHA-256，輸出目錄需尚未存在。

```sh
bash tools/build_wow64cpu.sh build/wine-wine-11.0 build/wine-81767.patch build/rosetta11
bash tools/setup_wine_rosetta.sh build/rosetta11/wow64cpu.dll
zsh installer/launch_steam.command 800x600
```

啟動器會檢查專用環境 `~/Library/Application Support/Wine/Wizardry8-Rosetta11` 裡的 DLL，並指定 `wow64cpu=n`。遊戲目錄以符號連結指回原繁中副本，共用同一批存檔。直接執行 `wine Wiz8.exe` 會略過此設定。可用 `W8_ROSETTA_FIX=0` 暫時切回原 Wine 環境。設定 `W8_QUICK_LOAD=1` 會以遊戲的 `/LOAD` 載入最新快速存檔，遊戲會更新 `CurrentGame.SAV`。

若 Sample Party 在 `BINKW32.DLL + 0x7B9E` 崩潰，需一併使用新版繁中 DLL。它會初始化影片播放器的 DirectDraw 指標，在無法建立畫面時使用遊戲既有的軟體繪製路徑。

### Steam 版 OpenGL 清晰度

維持原本能啟動的顯示模式。新版 `srDD_ZHTW.dll` 預設使用下列設定，可在遊戲目錄的 `wiz8_zh_tw.ini` 調整後重啟。

```ini
[OpenGL]
FixTileEdges=1
Anisotropy=8
CrispUI=0
HDText=0
```

- `FixTileEdges=1` 將原版 OpenGL 的 `GL_CLAMP` 改為 `GL_CLAMP_TO_EDGE`，避免放大時取樣到貼圖外的黑邊。重複平鋪的材質維持原設定。設為 0 可關閉。
- `Anisotropy` 針對具有 mipmap 的 RGB／RGBA 材質改善斜視細節，受驅動上限限制。為避免介面方格接縫，排除 128×128 RGB 貼圖，同尺寸的場景材質也會保留原本取樣。設為 1 關閉。
- `CrispUI=1` 讓動態更新的 128×128 RGB 介面貼圖使用最近鄰放大。點陣字筆畫會比較分明，非整數縮放時可能出現粗細不均。設為 0 恢復原本取樣。
- 在 Steam 原版使用 Noto Sans TC Regular 時，可開啟 `HDText=1`。12px 小字以 24px 取樣，保留原字寬和換行，縮短緊密行距內的字形並減淡陰影。支援 14px 以下的 640 像素寬介面文字。動態介面分塊會以兩倍解析度線性取樣，優先於 `CrispUI`。設回 `HDText=0` 後重啟即可恢復原路徑。
- 若驅動不支援各向異性過濾，會保留原有材質過濾。

在 `Dll/wiz8_zh_tw.log` 檢查關鍵字筆數、`actual=Cubic 11` 和首個漢字的 `ink` 數值。Wine 若在產生新日誌前就退出，代表尚不能從舊日誌判斷本次是否載入。原版路線不含 Fan-Patch 的滑鼠、視窗或退出提示修正。要回到英文版，直接執行來源目錄的遊戲。兩份 Saves 不會自動同步，移除副本前請先保留新存檔。

---

## Windows 版安裝與常見問題

## 一、開始之前：請先準備好遊戲本體與 Fan-Patch 1.28

在安裝繁體中文之前，請先完成以下兩步：

1. **安裝正版《巫術 8》（Wizardry 8）**
   - GOG 版或 Steam 版皆可。
2. **下載並安裝「Wizardry 8 Fan-Patch 1.28 (build 6735)」**
   - 可至 ModDB 下載 Fan-Patch 1.28：
     - [ModDB - Wizardry 8 Fan-Patch v1.28 (build 6709)](https://www.moddb.com/games/wizardry-8/downloads/wizardry-8-fan-patch-v128-build-6709)（安裝後再用啟動器更新至 build 6735）
     - 或至 [ModDB - Wizardry 8 下載專區](https://www.moddb.com/games/wizardry-8/downloads) 搜尋最新版的 Fan-Patch 1.28。
   - 將下載的 Fan-Patch 1.28 壓縮檔**解壓縮並直接覆蓋**到你的 `Wizardry 8` 遊戲資料夾（也就是有 `Wiz8.exe` 的那一層），確認資料夾內出現 **`Wiz8_v128.exe`** 與 **`Wiz8.dll`**。
   - **建議先檢查更新到 build 6735**：執行一次 `Wiz8_v128.exe`，若啟動器標題顯示的版本低於 `build 6735`，可按右上角 **Check for updates** 更新到最新版；詳細的畫面與啟動器勾選建議，請看 **[Fan-Patch 1.28 建議設定指南](docs/fanpatch-setup.md)**。

---

## 二、安裝繁體中文（只要 3 步驟）

1. **下載繁體中文一鍵安裝包**
   - 到本頁右側的 **[Releases](https://github.com/RubberSoul1126/wizardry8-zhtw/releases)** 下載最新版的安裝包壓縮檔（`Wizardry8-zhtw-vX.X.X.zip`）。
2. **解壓縮並執行一鍵安裝**
   - 把 ZIP 檔解壓縮到**桌面**或**遊戲資料夾**都可以。
   - 打開解壓後的資料夾，點兩下執行 **`install_zhtw.bat`**。
   - 安裝程式會自動偵測（或跳出視窗讓你點選）你的 `Wizardry 8` 遊戲資料夾，自動備份原檔並把所有繁中檔案放到對應位置。
   - 過程中若你是 **Windows 11**，系統會詢問是否一併修正「啟動時跳出俄文亂碼視窗」的問題，直接輸入 `Y` 即可自動修好。
3. **啟動遊戲**
   - 打開遊戲資料夾裡的 **`Wiz8_v128.exe`**。
   - 在啟動器裡選好你要的**全螢幕**或**視窗模式**，按下 **Play**，就可以直接玩繁體中文版了！

---

## 三、這個中文化包含什麼？

### 完整的繁體中文內容
- **介面與選單**：主選單、創角、職業、種族、屬性、技能、戰鬥、商店與系統設定。
- **裝備、法術、怪物與任務日誌**：所有道具名稱與說明、法術名稱與效果、怪物名稱、冒險事件日誌（並以濃墨黑褐／朱砂紅雙色區分已完成與進行中的任務，比原版更好閱讀）。
- **全部訊息與語音字幕**：探索提示、戰鬥紀錄、全 36 組隊員個性語音字幕。
- **全 165 位 NPC 對話與關鍵字清單**：完整翻譯 6,968 句 NPC 對話，右側對話關鍵字清單以「**中文 原英文**」並列顯示並自動換行（種族、陣營與純音譯地名亦採中英對照），方便搭配網路英文攻略查詢，且不影響原版關鍵字判定與存檔。

### 順手修好的 3 個 Fan-Patch 1.28 在中文環境下的小毛病
- **視窗模式滑鼠游標立刻出現**：修正 Fan-Patch 1.28 下高解析度視窗模式進遊戲後，滑鼠游標常要等很久才出現的問題。
- **離開遊戲不再出現莫名錯誤音效**：修正 Fan-Patch 1.28 啟動器殘留數值導致每次正常關遊戲都會發出 Windows 錯誤提示音的 bug。
- **Windows 11 啟動不跳亂碼視窗**：安裝程式可一鍵修正 Fan-Patch 1.28 在中文環境下 Windows 11 誤報俄文亂碼彈窗的問題。

---

## 四、常見問題（Q&A）

**Q：原本玩到一半的英文版存檔可以繼續玩嗎？**
可以！本補丁完全相容原版與 Fan-Patch 1.28 存檔，以前沒破完的存檔還可以繼續玩，隨時安裝或還原都不會影響存檔。

**Q：如果想換回英文原版怎麼辦？**
點兩下安裝包裡的 **`uninstall_zhtw.bat`**，選擇你的遊戲資料夾，就會自動移除所有繁中覆寫檔並還原原本的 `cfagent1.28.dll`（與 `Wiz8.dll`）。

**Q：可以更換中文字型或調整任務日誌顏色嗎？**
可以！用記事本打開遊戲資料夾裡的 `wiz8_zh_tw.ini`：
- 預設使用 Windows 內建的**新細明體（`PMingLiU`）**，免安裝任何字型即可清晰顯示。
- 如果你想改用開源點陣字 **[俐方體 Cubic 11](https://github.com/ACh-K/Cubic-11)**，只要把下載的 `Cubic_11.ttf` 放到遊戲目錄的 `Data\FONTS\`，再把 `wiz8_zh_tw.ini` 裡方案 B 的分號 `;` 拿掉即可切換。
- 任務日誌的已完成／進行中顏色（`DoneColor` / `ActiveColor`）也可直接在 `wiz8_zh_tw.ini` 裡調整。

**Q：安裝完啟動還是英文，怎麼辦？**
請確認兩件事：
1. 你啟動的是 **`Wiz8_v128.exe`**（不是舊版的 `Wiz8.exe`）。
2. 在 Fan-Patch 啟動器左側有勾選 **On CFAgent**（預設即為勾選）。

**Q：遇到當機、閃退、亂碼或翻譯錯誤該怎麼回報？**
歡迎直接到本專案的 **[Issues 頁面](https://github.com/RubberSoul1126/wizardry8-zhtw/issues)** 點選 **New issue**，並附上以下資料（可直接把圖片或檔案拖進輸入框上傳）：
1. **遊戲版本與情境**：例如 GOG / Steam 版、Windows 10 / 11、在什麼地點或操作時發生。
2. **畫面截圖**：若跳出 `Wizardry 8 Fan-Patch 1.28 Crash Log` 錯誤視窗，請務必截圖。
3. **紀錄檔（`wiz8_zh_tw.log`）**：位於遊戲資料夾內（與 `Wiz8_v128.exe` 同層），每次啟動會自動產生。
4. **進階閃退追蹤（僅在找不到原因時需要）**：用記事本打開遊戲資料夾內的 `wiz8_zh_tw.ini`，將 `[Debug]` 底下的 `DiagTrace=0` 改成 `DiagTrace=1`（或自行新增 `[Debug]` 與 `DiagTrace=1`），重現一次問題後，把新產生的 **`wiz8_zh_tw_diag.log`** 一併附上（測試完記得改回 `0`）。

---

<details>
<summary><strong>給開發者與想幫忙修錯字的朋友（點擊展開）</strong></summary>

### 專案目錄結構

```text
wizardry8-zhtw/
├── config/
│   └── wiz8_zh_tw.ini              # 預設設定檔範本
├── docs/                           # README 實機截圖
├── installer/                      # 一鍵安裝／還原腳本（打包進 Release ZIP）
│   ├── install_zhtw.bat
│   ├── uninstall_zhtw.bat
│   ├── 使用說明.txt
│   └── scripts/
│       ├── install_zhtw.ps1
│       └── uninstall_zhtw.ps1
├── src/
│   ├── wiz8_zh_tw.cpp              # 繁中字型渲染、CJK 斷行、關鍵字顯示與引擎修正 DLL
│   └── build.bat                   # MSVC x86 一鍵編譯腳本
├── tools/
│   ├── build_release.py            # 從原始碼直接編譯並套用到指定遊戲目錄
│   ├── make_release_zip.py         # 打包可發布至 GitHub Releases 的一鍵安裝 ZIP
│   ├── stringdata_tool.py          # STRINGDATA.DAT 拆解／打包
│   ├── dbs_tool.py                 # *.DBS 資料庫拆解／打包
│   ├── msg_tool.py                 # MESSAGES\*.MSG 與 QUOTES\*.MSG 拆解／打包
│   ├── nsf_tool.py                 # NPC SCRIPTS\*.NSF 拆解／打包
│   ├── keywords_tool.py            # 產生 NPC 對話關鍵字對照表 keywords_zh_tw.txt
│   └── fix_wiz8dll_win11_popup.py  # Fan-Patch 1.28 Win11 啟動彈窗修正工具
└── translations/
    ├── glossary.md                 # 專有名詞譯名規範
    ├── stringdata.json             # UI 介面字串譯稿
    ├── messages.json               # 系統訊息與語音字幕譯稿
    ├── npc_scripts.json            # 全 165 個 NPC 對話譯稿（6,968 筆）
    ├── keywords.json               # NPC 對話關鍵字清單譯稿（1,143 筆）
    └── dbs/                        # 道具、法術、怪物、任務日誌資料庫譯稿
```

### 從原始碼自行編譯與打包

需求：Visual Studio 2022（C++ x86 工具組）、Python 3.10+、本機正版 Wizardry 8 + Fan-Patch 1.28 build 6735。

```powershell
# 直接編譯並安裝到本機遊戲目錄
python tools\build_release.py install --game-dir "C:\GOG Games\Wizardry 8"

# 打包可供發布的一鍵安裝 ZIP（輸出至 dist\）
python tools\make_release_zip.py --version 1.0 --game-dir "C:\GOG Games\Wizardry 8"
```

### 協助修正譯文
歡迎直接修改 `translations/` 底下的 JSON 檔或 [translations/glossary.md](translations/glossary.md) 提交 Pull Request，請留意保留原文字串中的格式化佔位符（如 `%s`、`%d`、`%S`）與專有名詞一致性。

</details>

---

## 致謝與聲明

- 感謝以下社群專案讓本中文化成為可能：
  - **Wizardry 8 Fan-Patch 1.28**
  - [munument1/Wizardry8-KR](https://github.com/munument1/Wizardry8-KR)（DLL 掛鉤與字型渲染架構啟發）
  - [agluszak/wizardry-8-decomp](https://github.com/agluszak/wizardry-8-decomp)（反編譯原始碼參考，協助精準修正斷行、對話關鍵字與高解析滑鼠縮放）
- *Wizardry 8* 原版遊戲與資產版權皆屬原權利人所有，本專案僅提供中文化補丁與開源工具，不含任何原版遊戲執行檔或封裝資產，請支持正版遊戲。
- 本專案原創原始碼與工具以 [MIT License](LICENSE) 釋出。
