# PLAKORO HP 工具（SenseCAP Watcher 韌體）

在 SenseCAP Watcher（ESP32-S3、412×412 圓形觸控螢幕、滾輪）上計算 PLAKORO 角色 HP 的韌體。

## 功能

- **角色選擇**：23 個角色，皆為動態立繪；轉滾輪或左右滑動切換，按滾輪或點立繪確認。
- **HP 計算**
  - 環形血條沿螢幕外圈，從 12 點鐘方向順時針填滿。
  - 剩餘比例 51–100% 綠色、21–50% 橘色、1–20% 紅色。
  - 滾輪逆時針 +10、順時針 −10；HP 歸零顯示 KO。
  - 長按滾輪 2 秒回到角色選擇。
- **進化**：可進化的角色點立繪（或按滾輪）開啟進化選擇，一次前進或退回一階；進化時 HP 上限與目前 HP 各 +30，退回各 −30。初始 HP 上限 120。
- **回主畫面**：在角色選擇畫面長按滾輪 2 秒，出現提示後放開，回到 [watcher-launcher](https://github.com/RK0708/watcher-launcher) 主畫面；出現提示後轉動滾輪可取消。
- **關機**：在角色選擇畫面長按滾輪 5 秒後放開。使用電池時完全關機；接著 USB 時無法斷電，改為關閉螢幕待機，按一下滾輪喚醒（回到主畫面）。

## 環境需求

- ESP-IDF **v5.2.1**
- [SenseCAP-Watcher-Firmware](https://github.com/Seeed-Studio/SenseCAP-Watcher-Firmware)（提供板級支援套件），須與本專案放在**同一層資料夾**：

```
esp/
├── SenseCAP-Watcher-Firmware/
└── plakoro-hp/          ← 本專案
```

## 建置與燒錄

本程式安裝在 `ota_0` 分區，由 watcher-launcher 主畫面啟動。第一次使用請先依 watcher-launcher 的說明燒錄主畫面（它會寫入分區表），之後：

```powershell
. $HOME\esp\v5.2.1\esp-idf\export.ps1
cd plakoro-hp
idf.py set-target esp32s3
idf.py build
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 寫入 ota_0，預設 COM6
```

> ⚠️ 不要用 `idf.py flash`：它會把本程式寫進 `factory` 分區，蓋掉主畫面。
> 誤蓋時重新燒錄 watcher-launcher 即可。

> ⚠️ 燒錄前請先備份裝置的 `nvsfactory` 分區（0x9000，200 KB），裡面是出廠資料。
> 本專案的分區表保留 `nvsfactory` 與 `nvs` 的原始位置，燒錄不會覆蓋它們。

## 分區配置

與 watcher-launcher、watcher-dungeon 共用，三個專案的 `partitions.csv` 必須相同。

| 分區 | 位置 | 大小 | 說明 |
|---|---|---|---|
| nvsfactory | 0x9000 | 200 KB | 出廠資料（不可覆蓋） |
| nvs | 0x3B000 | 840 KB | 設定資料 |
| phy_init | 0x10D000 | 4 KB | |
| otadata | 0x10E000 | 8 KB | 下次開機要執行哪個程式 |
| factory | 0x110000 | 2 MB | watcher-launcher（主畫面） |
| ota_0 | 0x310000 | 10 MB | plakoro-hp（本程式） |
| ota_1 | 0xD10000 | 10 MB | watcher-dungeon |
| storage | 0x1710000 | 約 9 MB | 預留資料區 |

程式啟動時會把下次開機指回主畫面，所以重新開機或關機再開都會回到主畫面。

## 工具

### 動態立繪：`tools/gen_sprite.ps1`

將精靈圖（透明背景、格狀排列）轉成韌體用的動畫資料，自動偵測格線，並輸出解碼後的預覽圖供檢查。

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet assets\sprites\src\妙蛙種子.png -Id bulbasaur
# 格線偵測失敗時手動指定，例如巨金怪：-Cols 14 -Rows 6
```

產生 `main/images/spr_<Id>.c`，再到 `main/characters.c` 中宣告並指定給對應型態。角色名稱與 Id 的對照在 `assets/sprites/ids.json`。

### 中文字型：`tools/gen_fonts.ps1`

掃描 `main/*.c`、`main/*.h` 中用到的中文字，用 Noto Sans TC（SIL OFL 授權）產生 LVGL 點陣字型子集。修改任何中文文字或角色名稱後須重新執行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
```

## 程式結構

| 檔案 | 內容 |
|---|---|
| `main/main.c` | 硬體初始化、滾輪與按鍵事件、關機 |
| `main/ui.c` | 角色選擇、HP、進化三個畫面與操作 |
| `main/characters.c` | 角色清單、進化路線、立繪對應 |
| `main/sprite_player.c` | 動態立繪播放（RLE 解碼、縮放） |
| `main/fonts/` | 產生的中文字型 |
| `main/images/` | 產生的立繪動畫資料 |
| `assets/sprites/` | 原始精靈圖 |
