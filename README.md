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
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 寫入 ota_0 和立繪包，預設 COM6
```

`flash_app.ps1` 會把程式寫入 `ota_0`，把立繪包 `build\sprites.bin` 寫入 `storage`（立繪包約 5 MB，需要約 1 分鐘）。只改程式時加 `-AppOnly`，只改立繪時加 `-SpritesOnly`。

### 在另一台電腦或另一台 Watcher 上更新

```powershell
. $HOME\esp\v5.2.1\esp-idf\export.ps1
cd plakoro-hp
git pull
idf.py build
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 第一次：程式和立繪包都寫入
```

- 第一次燒錄（或這台 Watcher 的 `storage` 裡還沒有立繪包時）不要加參數，讓程式和立繪包一起寫入；只寫程式的話，角色會顯示成色塊和名字的第一個字。
- 之後只改程式時加 `-AppOnly`（約 10 秒），只改立繪時加 `-SpritesOnly`。
- `git pull` 後如果編譯出現指向其他電腦路徑的錯誤，刪除 `dependencies.lock` 再編譯即可（此檔案已不納入 git）。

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
| ota_0 | 0x310000 | 10 MB | plakoro-hp（本程式，約 1.1 MB） |
| ota_1 | 0xD10000 | 10 MB | watcher-dungeon |
| storage | 0x1710000 | 約 9 MB | plakoro-hp 的立繪包（約 5.2 MB） |

程式啟動時會把下次開機指回主畫面，所以重新開機或關機再開都會回到主畫面。

### 立繪放在 storage 分區

立繪不編進程式。建置時 `tools/pack_sprites.py` 會把 `assets/sprites/bin/*.spr` 打包成 `build/sprites.bin`，再燒進 `storage` 分區。`storage` 位在 flash 16 MB 以上，ESP32-S3 在這塊板子上無法直接映射，所以韌體要顯示某個角色時，才把該立繪讀進 PSRAM（`main/sprite_store.c`）。最近用過的立繪會保留在約 1.5 MB 的快取中。`storage` 裡沒有立繪包時，角色會改顯示色塊和名字的第一個字。

## 工具

### 動態立繪：`tools/gen_sprite.ps1`

將精靈圖（透明背景、格狀排列）轉成韌體用的動畫資料，自動偵測格線，並輸出解碼後的預覽圖供檢查。

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet assets\sprites\src\妙蛙種子.png -Id bulbasaur
# 格線偵測失敗時手動指定，例如巨金怪：-Cols 14 -Rows 6
```

產生 `assets/sprites/bin/<Id>.spr`（格式見 `main/sprite.h`）和預覽圖 `assets/previews/<Id>_preview.png`，再到 `main/characters.c` 把 Id 字串指定給對應的型態。下次 `idf.py build` 會自動重新打包，再用 `flash_app.ps1 -SpritesOnly` 燒錄即可。角色名稱與 Id 的對照在 `assets/sprites/ids.json`。

### 中文字型：`tools/gen_fonts.ps1`

掃描 `main/*.c`、`main/*.h` 中用到的中文字，用 Noto Sans TC（SIL OFL 授權）產生 LVGL 點陣字型子集。修改任何中文文字或角色名稱後須重新執行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
```

`main/battle_*` 的招式名稱與效果文字只放進 20、30 px 字型；80 px 字型只用於立繪的佔位字，不含這些文字（約省 2 MB）。

## 對戰資料

對戰沿用 VG 專案（[RK0708/VG](https://github.com/RK0708/VG)，私人儲存庫）的 PLAKORO 規則。`tools/gen_battle_data.py` 讀取 VG 的 `data/plakoro_*.json`，產生 `main/battle_data.h`、`battle_data.c`：

| 資料 | 內容 |
|---|---|
| 規則常數 | 起始 HP 120、每回合 3 顆能量骰（先攻第一回合 2 顆）、4 招、弱點 +20、同時歸零時出招方輸、進化骰 4 成功 2 失敗、進化 HP +30、進化骰組 5 顆能量骰 |
| `pk_battle_characters` | 29 種寶可夢：23 種角色骰 + 6 種進化型態；屬性、弱點、最大 HP、身高、立繪 id（對應 storage 分區的立繪包）、招式清單 |
| `pk_moves` | 243 招：196 招一般招式、8 招宣傳招式、39 招進化套組招式；屬性、能量需求、印刷傷害、成功面、角色骰次數、卡面文字，以及解析好的效果動作（`pk_action_t`，38 種動作、6 種條件；未知的類型或欄位會讓轉檔失敗） |
| `pk_evo_sets` | 妙蛙花、噴火龍、水箭龜三條進化路線，各階段 HP、能量骰數與招式池 |
| `pk_default_energy_die` | VG 骰組編輯器的預設能量骰（公面水、母面格、單晶片草／火、雙晶片草草／火火） |

> HP 工具已經使用 `pk_characters`（角色選擇清單），所以對戰用的角色表命名為 `pk_battle_characters`／`pk_battle_character_t`。

`main/battle_rules.c` 提供基本規則函式：能量骰各面的圖示、能量需求是否滿足（「無」可用任何剩餘能量）、弱點加成、依名稱（含 列空坐／烈空座 等別名）或立繪 id 找角色、依 id 找招式、找進化路線，以及屬性與骰面名稱（格顯示為鬥、飛顯示為空）。

VG 資料更新後，重新產生資料與字型（招式名稱與效果文字會加入字型），再重新編譯（VG 須放在本專案旁的 `..\VG`）：

```powershell
& "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe" tools\gen_battle_data.py ..\VG
powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
```

對戰圖片由 `tools/gen_battle_images.ps1` 從 VG 的 `assets/plakoro/` 複製到 `assets/battle/`（找不到 VG 時直接使用 `assets/battle/` 現有的圖），縮放後產生 `main/battle_images.c`（`bimg_*`）：屬性晶片 32×32（`bimg_types[]` 依 `pk_type_t` 排列）、角色骰面 40×40（`bimg_faces[]` 依 `pk_face_t` 排列）、進化骰成功／失敗 40×40、擲骰「成功」「失敗」字樣寬 300、霓虹娛樂城戰場背景取中央正方形縮成 412×412。寶可夢立繪直接用 storage 分區的立繪包（29 種都有）。

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_battle_images.ps1
```

> 目前還沒有畫面使用對戰資料，連結器會把它們略過。之後對戰畫面用到全部資料與圖片時，程式約 2.3 MB；ESP-IDF 建置時會拿程式大小和**最小的**程式分區（主畫面的 2 MB `factory`）比較，超過時建置會失敗，屆時需要處理這項檢查。

## 程式結構

| 檔案 | 內容 |
|---|---|
| `main/main.c` | 硬體初始化、滾輪與按鍵事件、關機 |
| `main/ui.c` | 角色選擇、HP、進化三個畫面與操作 |
| `main/characters.c` | 角色清單、進化路線、立繪對應 |
| `main/sprite_player.c` | 動態立繪播放（RLE 解碼、縮放） |
| `main/sprite_store.c` | 從 storage 分區讀取立繪到 PSRAM、快取 |
| `main/battle_data.c/.h` | 產生的對戰資料（角色、招式、效果、進化路線、規則常數） |
| `main/battle_rules.c/.h` | 對戰基本規則函式 |
| `main/battle_images.c/.h` | 產生的對戰圖片（`bimg_*`） |
| `main/fonts/` | 產生的中文字型 |
| `assets/sprites/src/` | 原始精靈圖 |
| `assets/sprites/bin/` | 產生的立繪（`.spr`） |
| `tools/pack_sprites.py` | 立繪打包（建置時自動執行） |
| `assets/battle/` | 從 VG 複製的對戰原始圖片 |
| `tools/gen_battle_data.py`、`tools/gen_battle_images.ps1` | 對戰資料與圖片產生工具 |
