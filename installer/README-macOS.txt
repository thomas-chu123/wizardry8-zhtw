《巫術 8》繁體中文補丁 macOS 安裝說明

本安裝包適用於 Apple Silicon Mac 上，透過 Wine 執行已購買的 Steam Mac 版遊戲。
安裝器會建立遊戲副本，不會修改 Steam 原始遊戲資料夾或原始存檔。

安裝前準備
1. 依專案 README 的「Steam macOS 原版搭配 Wine」完成 Wine 設定。安裝器會先偵測 Wine；若找不到，會提供官方 macOS 安裝說明連結。
2. 在 Wine 中先把 Steam 原版設定為 OpenGL、32-bit color，並確認能啟動。
3. 下載俐方體字型 Cubic_11.ttf。

安裝步驟
1. 解壓安裝 ZIP，打開解壓出的資料夾，點兩下「install_steam.command」。
2. 若 macOS 阻擋未簽署的命令檔，按住 Control 點擊檔案，再選「打開」。
3. 依序選取 Steam 遊戲資料夾（內含 Wiz8.exe）及 Cubic_11.ttf。
4. 安裝完成後，桌面會出現「Wizardry 8 繁中版.command」。

安裝器會驗證 Steam 遊戲執行檔版本與安裝目標。若繁中目標已存在，請先備份存檔並移走該目錄再安裝。
要回到英文版，直接由 Steam/Wine 啟動原始遊戲。繁中副本的存檔與英文版不會自動同步。
