# PLAKORO HP 工具（SenseCAP Watcher 韌體）

在 SenseCAP Watcher（ESP32-S3、412×412 圓形觸控螢幕、滾輪）上計算 PLAKORO 角色 HP 的韌體。

## 功能

- **角色選擇**：23 個角色，皆為 3D 動態立繪（取自 VG 專案，見下方「工具」）；轉滾輪或左右滑動切換，按滾輪或點立繪確認。
- **HP 計算**
  - 環形血條沿螢幕外圈，從 12 點鐘方向順時針填滿。
  - 剩餘比例 51–100% 綠色、21–50% 橘色、1–20% 紅色。
  - 滾輪逆時針 +10、順時針 −10；HP 歸零顯示 KO。
  - 長按滾輪 2 秒回到角色選擇。
- **屬性與弱點**：角色名稱前面顯示屬性圖示（選角色、HP、進化三個畫面）；HP 畫面在名稱和 HP 之間顯示「弱點：」加弱點屬性圖示。屬性與弱點取自 watcher-dungeon 的對戰資料（VG 專案），圖示讀自 watcher-dungeon 的對戰圖片包（在記憶卡上）；沒有圖片包時改顯示屬性文字（草、火……）。
- **記憶卡**：立繪和屬性圖示都從記憶卡讀，開機時自動把快閃裡更新過的圖片包複製到記憶卡（見下方「記憶卡」）。沒插記憶卡時，角色顯示成色塊和名字的第一個字。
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

`flash_app.ps1` 會把程式寫入 `ota_0`，把立繪包 `build\sprites.bin` 寫入 `storage`（立繪包約 6 MB，需要約 1 分鐘）。只改程式時加 `-AppOnly`，只改立繪時加 `-SpritesOnly`。

### 在另一台電腦或另一台 Watcher 上更新

```powershell
. $HOME\esp\v5.2.1\esp-idf\export.ps1
cd plakoro-hp
git pull
idf.py build
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 第一次：程式和立繪包都寫入
```

- 屬性圖示來自 watcher-dungeon 的對戰圖片包，要用 watcher-dungeon 的 `tools\flash_app.ps1` 燒錄過一次。
- 第一次燒錄（或這台 Watcher 的 `storage` 裡還沒有立繪包時）不要加參數，讓程式和立繪包一起寫入；只寫程式的話，角色會顯示成色塊和名字的第一個字。
- 之後只改程式時加 `-AppOnly`（約 10 秒），只改立繪時加 `-SpritesOnly`。
- `git pull` 後如果編譯出現指向其他電腦路徑的錯誤，刪除 `dependencies.lock` 再編譯即可（此檔案已不納入 git）。
- `git pull` 後如果 `sdkconfig.defaults` 有改過，要先刪掉 `sdkconfig` 再編譯：只要 `sdkconfig` 已經存在，ESP-IDF 就不會再讀 `sdkconfig.defaults`。最重要的一項是 LVGL 執行緒堆疊放在內部 RAM（`CONFIG_LVGL_PORT_TASK_STACK_ALLOC_EXTERNAL` 不設）：讀立繪、讀屬性圖示都在 LVGL 執行緒裡讀快閃記憶體，堆疊在 PSRAM 時會出現 `assert failed: spi_flash_disable_interrupts_caches_and_other_cpu`，換角色或進化就當機重開回到主畫面。可用下面的指令確認（應顯示 `is not set`）：

```powershell
Select-String -Path sdkconfig -Pattern LVGL_PORT_TASK_STACK_ALLOC_EXTERNAL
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
| ota_0 | 0x310000 | 10 MB | plakoro-hp（本程式，約 1.1 MB） |
| ota_1 | 0xD10000 | 10 MB | watcher-dungeon |
| storage | 0x1710000 | 約 9 MB | plakoro-hp 的立繪包（約 6.5 MB，最多 8 MB）；storage + 0x800000 起是 watcher-dungeon 的對戰圖片包。兩者開機時複製到記憶卡，程式從記憶卡讀 |

程式啟動時會把下次開機指回主畫面，所以重新開機或關機再開都會回到主畫面。

### 立繪包的傳遞：storage 分區 → 記憶卡

立繪不編進程式。建置時 `tools/pack_sprites.py` 會把 `assets/sprites/bin/*.spr` 打包成 `build/sprites.bin`（上限 0x800000 bytes），再燒進 `storage` 分區的開頭。`flash_app.ps1` 用 `esptool write_flash` 只抹除立繪包涵蓋的磁區，不會動到上方 watcher-dungeon 的對戰圖片包（`parttool write_partition` 會抹掉整個分區，所以不用它）。開機時立繪包會從 `storage` 複製到記憶卡（見下方「記憶卡」），韌體要顯示某個角色時，才從記憶卡把該立繪讀進 PSRAM（`main/sprite_store.c`）。最近用過的立繪會保留在約 1.5 MB 的快取中。記憶卡上沒有立繪包時，角色會改顯示色塊和名字的第一個字。

## 記憶卡（圖片從記憶卡讀）

立繪包和對戰圖片包都從 Watcher 的記憶卡讀取（`main/sd_assets.c`，plakoro-hp 和 watcher-dungeon 各有一份相同的檔案，改的時候兩邊要同步）：

- 燒錄方式不變：`tools\flash_app.ps1` 仍把圖片包寫進快閃的 `storage` 分區（plakoro-hp 的立繪包在開頭，冒險的對戰圖片包在偏移 0x800000）。快閃裡的這兩份只用來傳遞更新。
- 兩個程式開機時都會比對快閃和記憶卡上的圖片包（大小和 CRC-32），不同或卡上沒有就自動複製到記憶卡的 `WATCHER\` 資料夾：`SPRITES.BIN`（立繪包）、`BATTLE.BIN`（對戰圖片包），旁邊的 `.CRC` 檔記錄複製完成的版本。複製中螢幕顯示「正在把圖片複製到記憶卡」和百分比；全部重新複製約需 40 秒（記憶卡以 SPI 寫入約 150 KB/s），之後開機只多約 1 秒的比對。
- 之後只從記憶卡讀圖片。**沒插記憶卡時沒有圖片**：立繪顯示成色塊和名字的第一個字，屬性只顯示文字，程式其他功能照常。
- 記憶卡用 FAT 格式（不支援長檔名，所以檔名是 8.3 格式），程式不會格式化記憶卡；卡上原有的其他檔案不受影響。
- 記憶卡第一次初始化偶爾會出現 CRC 錯誤，程式最多重試 3 次；讀不到卡時不會當機，只是沒有圖片。

## 工具

### 動態立繪：`tools/import_vg_portraits.ps1`

立繪取自 VG 專案（github.com/RK0708/VG）的 PokeAPI 3D 動態圖集：`assets/plakoro/pokemon_portraits/animated/<id>_opponent.png`（正面圖），格數、每列格數和每格秒數讀自 VG 的 `scripts/plakoro_character_portrait_catalog.gd`。VG 更新立繪後，先 `git pull` VG（預設位置是本專案旁邊的 `..\VG`），再執行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1            # 全部 29 隻，約 3 分鐘
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -Only pikachu
```

VG 的圖集每格最長 256 px，全尺寸約 40 MB，放不進 8 MB 的立繪包，所以轉換時會縮小：原本 30 fps 的動畫每兩格取一格（15 fps），影格最長邊從 160 px 開始，每次縮 8 px，直到單隻不超過 400 KB（`-Budget`）。目前 29 隻合計約 6.5 MB，大多數是 160 px；格數多的小火龍、水箭龜為 120 px，噴火龍 136 px。臭泥（80 格）在 400 KB 內只能縮到 104 px，看起來比其他角色模糊，所以腳本裡的 `$BudgetFor` 給它 1 MB，維持 160 px（約 840 KB）。產生的 `.spr` 在 `assets/sprites/bin/`，預覽圖在 `assets/previews/`。之後 `idf.py build` 會重新打包，再用 `flash_app.ps1 -SpritesOnly` 燒錄；下次開機時，程式會自動把新的立繪包複製到記憶卡（約 25 秒）。

單張精靈圖也可以直接用 `tools/gen_sprite.ps1` 轉換（透明背景、格狀排列）。它會自動偵測格線，`-MaxSize` 用來縮小影格，`-Step` 用來抽格：

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet sheet.png -Id bulbasaur -Cols 6 -Rows 7 -Fps 15 -Step 2 -MaxSize 160
```

產生的立繪 Id 要和 `main/characters.c` 裡對應型態的 Id 字串一致。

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
| `main/characters.c` | 角色清單、進化路線、立繪對應、屬性與弱點 |
| `main/sprite_player.c` | 動態立繪播放（RLE 解碼、縮放） |
| `main/sprite_store.c` | 從記憶卡讀取立繪到 PSRAM、快取 |
| `main/sd_assets.c` | 掛載記憶卡、開機時把快閃裡更新過的圖片包複製到記憶卡、從記憶卡讀圖片包（與 watcher-dungeon 相同） |
| `main/battle_gfx.c` | 從記憶卡讀取 watcher-dungeon 的對戰圖片包（屬性圖示）、縮小圖片；複製自 watcher-dungeon，兩邊要保持一致 |
| `main/battle_images.h` | 對戰圖片包的圖片編號（watcher-dungeon 的 `tools/gen_battle_images.ps1` 產生，複製過來） |
| `main/pk_types.h` | 屬性編號（與 watcher-dungeon 的 `battle_data.h` 相同順序） |
| `main/fonts/` | 產生的中文字型 |
| `tools/import_vg_portraits.ps1` | 從 VG 專案的 3D 動態圖集重新產生全部立繪 |
| `assets/sprites/bin/` | 產生的立繪（`.spr`） |
| `tools/pack_sprites.py` | 立繪打包（建置時自動執行） |
