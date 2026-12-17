《巫術 8》繁體中文補丁 macOS 安裝說明

本安裝包適用於 Apple Silicon Mac 上，透過 Wine 執行已購買的 Steam Mac 版遊戲。
安裝器會建立遊戲副本，不會修改 Steam 原始遊戲資料夾或原始存檔。

安裝前準備
1. 依專案 README 的「Steam macOS 原版搭配 Wine」完成 Wine 設定。安裝器會先偵測 Wine；若找不到，會提供官方 macOS 安裝說明連結。
2. 在 Wine 中啟動 Steam 原版一次，確認遊戲能開啟。安裝器會只在繁中副本中設定 OpenGL 與 32-bit color，不會修改原版設定。
安裝包已包含俐方體字型 Cubic_11.ttf 與 SIL Open Font License 授權文件，不需另行下載。

安裝步驟
1. 解壓安裝 ZIP，打開解壓出的資料夾，點兩下「install_steam.command」。
2. 若 macOS 阻擋未簽署的命令檔，按住 Control 點擊檔案，再選「打開」。
3. 選取 Steam 遊戲資料夾（內含 Wiz8.exe）。安裝器會自動安裝隨附的俐方體字型。
4. 安裝完成後，桌面會出現「Wizardry 8 繁中版.command」。

安裝器會驗證 Steam 遊戲執行檔版本與安裝目標。若繁中目標已存在，請先備份存檔並移走該目錄再安裝。
要回到英文版，直接由 Steam/Wine 啟動原始遊戲。繁中副本的存檔與英文版不會自動同步。
