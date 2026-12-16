# Vanilla HD 2×（Steam Mac 繁中版）

關閉遊戲，在專案根目錄使用 Python 3.10 以上執行。預設目標為 Wine 的 Wizardry 8 Vanilla ZHTW，可用 `--game "遊戲目錄"` 指定另一份相同版本。

```sh
python3 tools/manage_vanilla_hd.py check
python3 tools/manage_vanilla_hd.py install
```

還原時執行 `python3 tools/manage_vanilla_hd.py remove`。保留遊戲根目錄的 `.vanilla-hd-2x.sha256`，還原時會核對清單，只刪除內容未變動的貼圖。空目錄會保留。

## 從自己的原版重建

輸出目錄必須尚未存在。貼圖和模型只在本機使用，不放入 Git。

```sh
python3 -m venv .venv
.venv/bin/pip install Pillow opencv-contrib-python-headless==4.12.0.88
mkdir -p build
curl -fL https://raw.githubusercontent.com/Saafke/FSRCNN_Tensorflow/master/models/FSRCNN_x2.pb -o build/FSRCNN_x2.pb
game="$HOME/Library/Application Support/Wine/Wizardry8/drive_c/Games/Wizardry 8 Vanilla ZHTW"
.venv/bin/python tools/vanilla_hd.py "$game" build/FSRCNN_x2.pb build/Vanilla-HD-2x
```

只讀取 LEVELS.SLF 與 MONSTERS.SLF 的 TGA。彩色圖採用 FSRCNN 2×，透明通道與灰階圖使用雙線性插值，動畫仍使用原有 IFL。略過 5 筆空檔。模型放大可能改變細節，請在遊戲中檢查遠景、接縫與透明邊緣。
