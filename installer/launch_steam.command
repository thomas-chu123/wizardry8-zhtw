#!/bin/zsh
# 視窗解析度（寬x高），只需修改下一行。原尺寸 640x480，放大可用 800x600 或 1024x768。
WINDOW_SIZE="640x480"

set -eu
export W8_WINDOW_SIZE="${1:-$WINDOW_SIZE}"
if [[ ! "$W8_WINDOW_SIZE" =~ '^[1-9][0-9]{2,3}x[1-9][0-9]{2,3}$' ]] ||
   (( ${W8_WINDOW_SIZE%x*} < 640 || ${W8_WINDOW_SIZE%x*} > 4096 ||
      ${W8_WINDOW_SIZE%x*} * 3 != ${W8_WINDOW_SIZE#*x} * 4 )); then
    print -u2 '請使用 4:3 解析度，例如 640x480、800x600 或 1024x768。'
    exit 2
fi
print "要求的遊戲視窗尺寸為 $W8_WINDOW_SIZE，若超出桌面可用範圍會保留原尺寸。"
export WINEPREFIX="$HOME/Library/Application Support/Wine/Wizardry8"
cd "$WINEPREFIX/drive_c/Games/Wizardry 8 Vanilla ZHTW"
wine="$HOME/.local/bin/wine"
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
    if "$wine" Wiz8.exe /WINDOW >"$log" 2>&1; then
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
