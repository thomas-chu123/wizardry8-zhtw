#!/bin/zsh
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "$0")" && pwd)"
PYTHON="$(command -v python3 || true)"
if [[ -f "$SCRIPT_DIR/files/srDD_ZHTW.dll" && -d "$SCRIPT_DIR/payload/tools" ]]; then
    DLL="$SCRIPT_DIR/files/srDD_ZHTW.dll"
    PAYLOAD="$SCRIPT_DIR/payload"
    LAUNCHER_SOURCE="$SCRIPT_DIR/launch_steam.command"
else
    PROJECT_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
    DLL="$PROJECT_ROOT/build/srDD_ZHTW.dll"
    PAYLOAD="$PROJECT_ROOT"
    LAUNCHER_SOURCE="$SCRIPT_DIR/launch_steam.command"
fi
DEFAULT_SOURCE="$HOME/Library/Application Support/Steam/steamapps/common/Wizardry8/Wizardry 8.app/Contents/Resources/drive_c/Games/Wizardry 8"
[[ -d "$DEFAULT_SOURCE" ]] || DEFAULT_SOURCE="$HOME"
TARGET="$HOME/Library/Application Support/Wine/Wizardry8/drive_c/Games/Wizardry 8 Vanilla ZHTW"

show_error() {
    /usr/bin/osascript -e "display dialog \"$1\" buttons {\"好\"} default button 1 with icon stop" >/dev/null
    exit 1
}

find_wine() {
    local path_candidate candidate
    path_candidate="$(command -v wine 2>/dev/null || true)"
    for candidate in "$HOME/.local/bin/wine" "$path_candidate" /opt/homebrew/bin/wine /usr/local/bin/wine; do
        [[ -n "$candidate" && -x "$candidate" ]] || continue
        if "$candidate" --version >/dev/null 2>&1; then
            print -r -- "$candidate"
            return 0
        fi
    done
    return 1
}

[[ -n "$PYTHON" ]] || show_error '找不到 Python 3。請先安裝 Python 3.10 或更新版本。'
[[ -f "$DLL" && -d "$PAYLOAD/tools" && -d "$PAYLOAD/translations" ]] || show_error '安裝包不完整，請重新下載 macOS 安裝 ZIP。'
if ! WINE_BIN="$(find_wine)"; then
    ACTION="$(/usr/bin/osascript -e 'button returned of (display dialog "尚未找到可執行的 Wine。請先安裝 Wine，再重新執行安裝器。要開啟 Wine 官方 macOS 安裝說明嗎？" buttons {"稍後安裝", "開啟安裝說明"} default button "開啟安裝說明" with icon caution)' 2>/dev/null || true)"
    [[ "$ACTION" == "開啟安裝說明" ]] && /usr/bin/open 'https://wiki.winehq.org/MacOS'
    exit 0
fi
[[ ! -e "$TARGET" ]] || show_error '繁中安裝目標已存在。請先備份存檔並移走既有目標資料夾，再重新安裝。'

SOURCE="$(/usr/bin/osascript - "$DEFAULT_SOURCE" <<'APPLESCRIPT' 2>/dev/null || true
on run argv
    set sourcePath to item 1 of argv
    try
        return POSIX path of (choose folder with prompt "請選擇乾淨的 Steam《Wizardry 8》遊戲資料夾（內含 Wiz8.exe）" default location POSIX file sourcePath)
    on error
        return ""
    end try
end run
APPLESCRIPT
)"
[[ -n "$SOURCE" ]] || exit 0
FONT="$(/usr/bin/osascript - "$HOME/Downloads" <<'APPLESCRIPT' 2>/dev/null || true
on run argv
    set fontFolder to item 1 of argv
    try
        return POSIX path of (choose file with prompt "請選擇俐方體 Cubic_11.ttf 字型檔" default location POSIX file fontFolder)
    on error
        return ""
    end try
end run
APPLESCRIPT
)"
[[ -n "$FONT" ]] || exit 0

mkdir -p "$(dirname -- "$TARGET")"
TMP_JSON="$(/usr/bin/mktemp -t wizardry8-keywords)"
trap 'rm -f "$TMP_JSON"' EXIT
export WIZ8_KEYWORDS_JSON="$TMP_JSON"

if ! "$PYTHON" "$PAYLOAD/tools/install_steam.py" "$SOURCE" "$TARGET" \
    --font "$FONT" --dll "$DLL"; then
    show_error '安裝未完成。請確認你選的是已設定 OpenGL/32-bit color 的乾淨 Steam 遊戲資料夾，並確認錯誤訊息後重試。'
fi

LAUNCHER="$HOME/Desktop/Wizardry 8 繁中版.command"
/bin/cp "$LAUNCHER_SOURCE" "$LAUNCHER"
/bin/chmod +x "$LAUNCHER"
/usr/bin/osascript -e 'display dialog "繁體中文版本已安裝。桌面已建立「Wizardry 8 繁中版.command」，點兩下即可啟動。" buttons {"好"} default button 1 with icon note'
