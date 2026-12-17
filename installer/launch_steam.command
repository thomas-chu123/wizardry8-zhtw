#!/bin/zsh
# 視窗解析度（寬x高），只需修改下一行。原尺寸 640x480，放大可用 800x600 或 1024x768。
WINDOW_SIZE="640x480"

# 抗鋸齒擇一，OFF、SSAA2、SSAA4、MSAA4、MSAA8（受驅動上限限制）
W8_AA="SSAA2"
# 各向異性過濾，1 關閉，可用 2、4、8、16
W8_AF=16

set -eu
case "$W8_AA" in
    OFF|SSAA2|SSAA4|MSAA4|MSAA8) ;;
    *) print -u2 "抗鋸齒模式錯誤：$W8_AA"; exit 2 ;;
esac
case "$W8_AF" in
    1|2|4|8|16) ;;
    *) print -u2 "材質過濾倍率錯誤：$W8_AF"; exit 2 ;;
esac
export W8_AA W8_AF
export W8_WINDOW_SIZE="${1:-$WINDOW_SIZE}"
if [[ ! "$W8_WINDOW_SIZE" =~ '^[1-9][0-9]{2,3}x[1-9][0-9]{2,3}$' ]] ||
   (( ${W8_WINDOW_SIZE%x*} < 640 || ${W8_WINDOW_SIZE%x*} > 4096 ||
      ${W8_WINDOW_SIZE%x*} * 3 != ${W8_WINDOW_SIZE#*x} * 4 )); then
    print -u2 '請使用 4:3 解析度，例如 640x480、800x600 或 1024x768。'
    exit 2
fi
print "要求的遊戲視窗尺寸為 $W8_WINDOW_SIZE，若超出桌面可用範圍會保留原尺寸。"
export WINEPREFIX="$HOME/Library/Application Support/Wine/Wizardry8"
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
wine="$(find_wine || true)"
[[ -n "$wine" ]] || {
    print -u2 '找不到 Wine。請安裝 Wine 後重新啟動遊戲。'
    exit 1
}
# The private prefix links to the original game and saves. Wine prefers
# its bundled wow64cpu unless the native override is explicit.
fixed="$WINEPREFIX-Rosetta11"
if [[ -f "$fixed/wizardry8.sha256" && "${W8_ROSETTA_FIX:-1}" != 0 ]]; then
    if [[ "$("$wine" --version)" != wine-11.0 ]] ||
       ! (cd "$fixed" && shasum -a 256 -c wizardry8.sha256); then
        print -u2 'Wine 版本或 Rosetta 修正檔已變更，請檢查後再啟動。'
        exit 1
    fi
    export WINEPREFIX="$fixed"
    export WINEDLLOVERRIDES="wow64cpu=n${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}"
fi
cd "$WINEPREFIX/drive_c/Games/Wizardry 8 Vanilla ZHTW"
game_args=(/WINDOW)
if [[ "${W8_QUICK_LOAD:-0}" == 1 ]]; then
    game_args+=(/LOAD)
fi
[[ -x "$wine" && -f Wiz8.exe && -f Dll/srDD_ZHTW.dll ]] || {
    print -u2 '找不到 Wine、Wiz8.exe 或繁中 DLL。'
    exit 1
}

# Only suppress the Wine debugger for this launch. A debugger window can
# otherwise keep the failed process alive indefinitely.
export WINEDLLOVERRIDES="winedbg.exe=d${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}"
export WINEDEBUG=+loaddll
mkdir -p LaunchLogs
for attempt in 1 2 3; do
    log="$PWD/LaunchLogs/start-$attempt.log"
    print "正在啟動《巫術 8》繁中版（$attempt/3）"
    started=$SECONDS
    if "$wine" Wiz8.exe "${game_args[@]}" >"$log" 2>&1; then
        exit 0
    else
        result=$?
    fi
    # Never restart after the renderer has loaded, including save/load errors.
    if (( attempt == 3 || SECONDS - started >= 30 )) ||
       grep -qi 'srDD_ZHTW\.dll' "$log" ||
       ! grep -Eqi '00004DC9 at address 7BF2123D|Exception frame is not in stack limits' "$log"; then
        tail -n 10 "$log" >&2
        print -u2 "遊戲已退出（$result），日誌在 $log"
        exit "$result"
    fi
    print 'Wine 在載入顯示驅動前發生例外，稍後重試。'
    sleep 2
done
