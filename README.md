# PLAKORO HP 工具（SenseCAP Watcher 韌體）

在 SenseCAP Watcher（ESP32-S3、412×412 圓形觸控螢幕、滾輪）上計算 PLAKORO 角色 HP 的韌體。

## 目前狀態（2026-12-14）

三個專案（主畫面 watcher-launcher、[PLAKORO HP](https://github.com/RK0708/Watcher)、[冒險 watcher-dungeon](https://github.com/RK0708/watcher-dungeon)）的整體進度、交接步驟、待辦和還沒在實機確認的項目，統一寫在 **watcher-dungeon README 的「目前狀態與接手步驟」**，以那裡為準。

- 2026-12-14 確認：Watcher 上三個程式都已是 GitHub 上的最新版（含 2026-12-14 的新分區表），記憶卡 `WATCHER\` 的七個包也是最新的，不用重新燒錄或複製。
- 換電腦時三個專案都要 `git pull`；兩台電腦會燒錄同一台 Watcher，不確定裝置上是哪一版時，三個專案都重新建置並燒錄（燒錄方式見各自 README，燒錄後確認 `nvsfactory` 沒被改動）。
- PLAKORO HP 目前的內容：23 個角色的 3D 動態立繪（正面 44 張、背面 29 張，另有 29 隻的異色版正面與背面 58 張；另有冒險用的異色閃光特效 1 張；立繪包共 132 張、28,215,168 bytes，2026-12-14 裁掉重複的動畫後）、HP 計算、屬性與弱點、進化；電腦模擬器。
- 裝置上的程式是 `b95074a`（新分區表；程式最後一次修改是 `177ba51`）。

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
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 寫入 ota_0，預設 COM6
```

`flash_app.ps1` 只把程式寫入 `ota_0`（約 10 秒）。立繪包 `build\sprites.bin` 不燒錄，改立繪後用讀卡機複製到記憶卡（見下方「記憶卡」）。

### 在另一台電腦或另一台 Watcher 上更新

```powershell
. $HOME\esp\v5.2.1\esp-idf\export.ps1
cd plakoro-hp
git pull
idf.py build
powershell -ExecutionPolicy Bypass -File tools\flash_app.ps1     # 程式
```

- 立繪包和屬性圖示（watcher-dungeon 的對戰圖片包）都要在記憶卡上：立繪有改時，用讀卡機執行 `tools\copy_to_card.ps1`（見下方「記憶卡」）；卡上沒有的話，角色會顯示成色塊和名字的第一個字。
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
| factory | 0x110000 | 4 MB | watcher-launcher（主畫面） |
| ota_0 | 0x510000 | 8 MB | plakoro-hp（本程式，約 1.2 MB） |
| ota_1 | 0xD10000 | 16 MB | watcher-dungeon |

> 2026-12-14 改過分區表：factory 2 MB → 4 MB，ota_0 移到 0x510000、10 MB → 8 MB，ota_1 併入已不使用的 storage 變成 16 MB（開機程式不接受超過 16 MB 的程式分區，試過 18.9 MB 會開不起來；最後約 2.9 MB 未分配）。原因：ESP-IDF 編譯時拿每個程式和**最小的程式分區**比，原本 factory 的 2 MB 是三個程式共同的上限（冒險只剩約 425 KB）；現在上限是 4 MB。改表後要寫入新的分區表（0x8000），並重新燒錄主畫面和 PLAKORO HP（ota_0 位置變了）；冒險的 ota_1 起點沒變。nvsfactory、nvs 的位置沒變，存檔不受影響。

程式啟動時會把下次開機指回主畫面，所以重新開機或關機再開都會回到主畫面。

### 立繪包

立繪不編進程式。建置時 `tools/pack_sprites.py` 會把 `assets/sprites/bin/*.spr` 打包成 `build/sprites.bin`，用讀卡機複製到記憶卡的 `WATCHER\SPRITES.BIN`（見下方「記憶卡」）。韌體要顯示某個角色時，才從記憶卡把該立繪讀進 PSRAM（`main/sprite_store.c`，最多 128 張），最近用過的立繪會保留在約 1.5 MB 的快取中。記憶卡上沒有立繪包時，角色會改顯示色塊和名字的第一個字。

## 記憶卡（圖片從記憶卡讀）

立繪包和冒險的圖片、字型、貼圖、音樂都只放在 Watcher 的記憶卡上（`main/sd_assets.c`，plakoro-hp 和 watcher-dungeon 各有一份相同的檔案，改的時候兩邊要同步）。2026-12-11 起不再經過快閃的 `storage` 分區，所以圖片包大小只受記憶卡容量限制（之前立繪包上限 8 MB，背面立繪放不下）：

- 記憶卡的 `WATCHER\` 資料夾：`SPRITES.BIN`（立繪包，plakoro-hp 的 `build\sprites.bin`，正面 44 張（寶可夢 35、人物 9）+ 背面 29 張 + 異色版 58 張 + 閃光特效 1 張，共 132 張、31,048,648 bytes）、`BATTLE.BIN`（對戰圖片包，watcher-dungeon 的 `assets\battle_pack.bin`）；另外有冒險自己的 `OBJECTS.BIN`、`FONTS.BIN`、`TEXTURES.BIN` 和音樂 `*.WAV`（見 watcher-dungeon 的 README）。
- **更新圖片包的方式**：建置後把記憶卡從 Watcher 取出、插進讀卡機，執行（`E:` 換成讀卡機的磁碟代號）：

  ```powershell
  powershell -ExecutionPolicy Bypass -File tools\copy_to_card.ps1 -Drive E:
  ```

  兩個專案都有這支一樣的腳本，會複製全部的包和音樂（找不到的略過；`-SpritesOnly` 只複製立繪包、`-BattleOnly` 只複製冒險的四個包、`-MusicOnly` 只複製音樂），複製後比對內容，並刪掉舊版留下的 `.CRC` 檔。只接受「卸除式磁碟」，避免寫錯硬碟。複製完先在 Windows 退出磁碟再拔卡，插回 Watcher。
- `tools\flash_app.ps1` 只燒錄程式（`-AppOnly` 仍可加，效果相同；`-SpritesOnly`、`-PicturesOnly` 已移除）。快閃 `storage` 分區裡舊的圖片包不再使用，留著不影響。
- 開機時只掛載記憶卡並記錄兩個檔案的大小（`sd_assets: /sdcard/WATCHER/SPRITES.BIN: … bytes on the card`），不再複製或比對，開機也比較快。
- **沒插記憶卡或缺檔案時沒有圖片**：立繪顯示成色塊和名字的第一個字，屬性只顯示文字，程式其他功能照常。
- 記憶卡用 FAT 格式（8.3 檔名），程式不會格式化記憶卡，也不會寫入記憶卡；卡上原有的其他檔案不受影響。
- 記憶卡第一次初始化偶爾會出現 CRC 錯誤，程式最多重試 3 次；讀不到卡時不會當機，只是沒有圖片。

## 工具

### 動態立繪：`tools/import_vg_portraits.ps1`

立繪取自 VG 專案（github.com/RK0708/VG）的 PokeAPI 3D 動態圖集：`assets/plakoro/pokemon_portraits/animated/<id>_opponent.png`（正面圖），格數、每列格數和每格秒數讀自 VG 的 `scripts/plakoro_character_portrait_catalog.gd`。VG 更新立繪後，先 `git pull` VG（預設位置是本專案旁邊的 `..\VG`），再執行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1            # 全部 29 隻，約 3 分鐘
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -Only pikachu
```

VG 的圖集每格最長 256 px，全尺寸約 40 MB（當時立繪包上限 8 MB；現在放記憶卡已沒有這個上限，但為了讀取速度與 PSRAM 快取仍維持預算），所以轉換時會縮小：原本 30 fps 的動畫每兩格取一格（15 fps），影格最長邊從 160 px 開始，每次縮 8 px，直到單隻不超過 400 KB（`-Budget`）。目前 29 隻大多數是 160 px。格數多的小火龍、水箭龜原本只有 120 px、噴火龍 136 px，看起來模糊，所以 `$BudgetFor` 給它們較大的預算（小火龍、水箭龜 160 px；噴火龍對戰時還會放大 145%，所以 `$MaxSizeFor` 從 224 px 開始，現在約 200 px）。臭泥（80 格）在 400 KB 內只能縮到 104 px，看起來比其他角色模糊，所以腳本裡的 `$BudgetFor` 給它 1 MB，維持 160 px（約 840 KB）。產生的 `.spr` 在 `assets/sprites/bin/`，預覽圖在 `assets/previews/`。

**VG 以外的立繪**（使用者提供的圖集，原圖在 `assets/portraits_extra/`，目前給道館館主和之後的四天王用，只有正面）：用 `tools\gen_sprite.ps1 -Sheet assets\portraits_extra\<id>.webp -Id <id> -Cols <欄> -Rows <列> -Fps 15 -MaxSize 160` 轉換，空白格會自動略過。

| id | 寶可夢 | 欄×列 | 格數 | 大小 |
|---|---|---|---|---|
| `starmie` | 寶石海星 | 6×7 | 41 | 159×160 |
| `vileplume` | 霸王花 | 3×10 | 30 | 160×111 |
| `arcanine` | 風速狗 | 7×8 | 52 | 123×160 |
| `lapras` | 拉普拉斯 | 8×8 | 60 | 160×146 |
| `raichu` | 雷丘 | 4×8 | 30 | 101×160 |
| `rhydon` | 鑽角犀獸 | 5×8 | 39 | 150×160 |

**人物（3D 模型算繪，2026-12-12 起停用）**：冒險改回使用像素圖與使用者提供的插畫，這些 3D 立繪目前沒有程式使用，但仍留在立繪包裡（共 73 張）。算繪結果 `assets/portraits_extra/*_anim.png` 和模型都不放進 git；轉好的 `.spr` 有放。以下保留做法，之後要用時參考。原本是大木博士（冒險的開場動畫）和道館的訓練家、館主。模型（Let's Go 的 `.smd` 和 `*_col.png` 貼圖）放在 `assets/models/<id>/`，不放進 git。Blender 5 沒有 Collada／SMD 匯入，所以 `tools/render_trainer.py` 自己讀 SMD、用骨架權重蒙皮、擺出各人的動作，鏡頭自動框住全部影格，算繪到 `assets/portraits_extra/<id>_anim.png`（`--still` 只算第一格到 `<id>_still.png`，用來看姿勢）：

    "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --python tools\render_trainer.py -- <id>
    powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet assets\portraits_extra\<id>_anim.png -Id <id> -Cols 6 -Rows <列> -Fps 15 -MaxSize 200

| id | 人物 | 用途 | 動作 | 格數 |
|---|---|---|---|---|
| `oak` | 大木博士 | 開場動畫 | 右手揮手 | 24 |
| `brock` | 小剛 | 第一道館館主 | 雙手叉腰、呼吸、點頭 | 30 |
| `hiker` | 登山男 | 第一道館訓練家 | 左手叉腰、右手大力揮手、身體彈跳 | 24 |
| `misty` | 小霞 | 第二道館館主 | 左手叉腰、右手舉起揮動、輕跳 | 24 |
| `swimmer` | 比基尼姐姐 | 第二道館訓練家 | 雙手 V 字舉高、左右搖擺 | 30 |
| `surge` | 馬志士 | 第三道館館主 | 雙手握拳秀二頭肌、一下一下用力 | 24 |
| `engineer` | 工程師 | 第三道館訓練家 | 拿扳手碰安全帽、另一手放下、輕晃 | 30 |
| `erika` | 莉佳 | 第四道館館主 | 雙手在身前交疊、輕輕搖擺、微微點頭 | 36 |
| `lass` | 迷你裙 | 第四道館訓練家 | 歪頭在臉旁小小揮手 | 24 |

動作寫在腳本的 `pose_<id>()`：以右手為準寫成對世界軸的旋轉（右臂 Z +72 放下、Z 負值舉起），左手自動鏡像。`hat` 讓帽子單獨轉動（材質 `obj` 且只綁在 Head 骨頭上的頂點，以頭的關節為中心，例如工程師的安全帽），`hat_shift` 讓帽子左右平移；`smooth()`／`mix()` 可在兩個姿勢之間過渡。`--still` 會算 t = 0、1/4、1/2、3/4 四格並排，方便檢查。注意前臂、手的旋轉軸會跟著上臂轉（例如手臂放下後，前臂要往前彎是用 Y 軸）。之後 `idf.py build` 會重新打包，再用讀卡機執行 `tools\copy_to_card.ps1 -Drive <代號> -SpritesOnly` 複製到記憶卡（見上方「記憶卡」）。

**背面圖（玩家側）**：VG 每隻也有 `<id>_player.png`（從背後看的動態圖，冒險的天空之柱對戰時我方用）。用 `-View player` 轉換，產生 `<id>_back.spr`（立繪 id 是 `<id>_back`，例如 `pikachu_back`），尺寸規則和正面一樣（160 px 起、每隻 400 KB、臭泥 1 MB）：

```powershell
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -View player
```

背面 29 隻合計約 6.6 MB，正面加背面約 13 MB。

**異色版（2026-12-12）**：VG 的 `SHINY_ANIMATIONS`（`<id>_opponent_shiny.png`、`<id>_player_shiny.png`，PokeAPI 的 front_shiny／back_shiny）用 `-Shiny` 轉換，產生 `<id>_shiny.spr`、`<id>_back_shiny.spr`（立繪 id 例如 `pikachu_shiny`、`pikachu_back_shiny`），尺寸規則相同。29 隻正面約 5.9 MB、背面約 5.8 MB。程式目前還沒有使用異色立繪，只是放在立繪包裡備用。立繪包最多 192 張（`sprite_store.c` 的 `MAX_SPRITES`，冒險也有同一份；超過的話整個立繪包讀不到，兩個程式都要一起改並燒錄）。

```powershell
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -Shiny
powershell -ExecutionPolicy Bypass -File tools\import_vg_portraits.ps1 -View player -Shiny
```

**異色閃光特效**（冒險的異色寶可夢用）：`assets/effects/shiny_sparkle_sheet.png`（使用者提供的 Ruby/Sapphire 異色閃光，ripped by JoeyKobalt；6×6 格洋紅底，右下角白框那格不用）由 `tools/make_sparkle.ps1` 去背、取 35 格，轉成 `shiny_sparkle.spr`（71×69 px、每秒 15 格，約 10 KB）。`-MaxStep`（抽格省空間）會讓動畫明顯卡頓，不要用；立繪包放在記憶卡上，不需要省空間。

單張精靈圖也可以直接用 `tools/gen_sprite.ps1` 轉換（透明背景、格狀排列）。它會自動偵測格線，`-MaxSize` 用來縮小影格，`-Step` 用來抽格：

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_sprite.ps1 -Sheet sheet.png -Id bulbasaur -Cols 6 -Rows 7 -Fps 15 -Step 2 -MaxSize 160
```

產生的立繪 Id 要和 `main/characters.c` 裡對應型態的 Id 字串一致。

### 重複的動畫：`tools/trim_sprite_loop.py`（2026-12-14）

有些素材的動畫是同一段重複好幾次：臭泥正面、背面（20 格 × 4）、噴火龍正面、背面（24 格 × 4）、山男、小霞、大木博士、馬志士（12 格 × 2）。重複的那幾段和第一段只差壓縮雜訊（平均色差約 1.5／255），第 20 格接回第 1 格也很順，所以只保留第一段，畫面看起來一樣（每秒格數不變，只是循環得比較頻繁）。這 8 張從 4.14 MB 變成 1.31 MB，臭泥正面 839 KB → 211 KB、背面 921 KB → 231 KB，顯示時佔的 PSRAM 也一樣變少。異色版都是真正的 40 格，沒有重複。

```powershell
python -I tools\trim_sprite_loop.py assets\sprites\bin\grimer.spr        # 只檢查：有沒有重複、幾格一段
python -I tools\trim_sprite_loop.py assets\sprites\bin\grimer.spr 20     # 只留前 20 格
```

之後 `idf.py build` 重建 `build\sprites.bin`，再用 `tools\copy_to_card.ps1` 複製到記憶卡（韌體不用重新燒錄）。新匯入的立繪也可以先用它檢查一次。

### 中文字型：`tools/gen_fonts.ps1`

掃描 `main/*.c`、`main/*.h` 中用到的中文字，用 Noto Sans TC（SIL OFL 授權）產生 LVGL 點陣字型子集。修改任何中文文字或角色名稱後須重新執行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
```

## 電腦模擬器（2026-12-13）

這個程式可以在電腦上用模擬器執行，改完先試，沒問題再燒錄。點兩下桌面上的「Watcher 模擬器」會從主畫面開始；只想直接開這個程式，執行 `tools\sim.cmd`。操作方式、`tools\sim.ps1` 的選項（`-NewSave`、`-Seed`、`-Play` 自動操作）、哪些要在 Watcher 上確認、各檔案的用途，都寫在 watcher-launcher README 的「電腦模擬器」。

## 畫面串流與錄影（2026-12-13）

- **畫面串流**：三個專案都已在 2026-12-14 移除（`screen_stream.c` 與 watcher-launcher 的 `tools\screen_view.py` 都刪掉）。它開機就佔用約 350 KB PSRAM，冒險玩久了，立繪和 3D 能量骰會配置不到記憶體。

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
| `tools/make_sparkle.ps1` | 把異色閃光精靈圖轉成 `shiny_sparkle.spr`（冒險的異色立繪特效） |
| `assets/sprites/bin/` | 產生的立繪（`.spr`） |
| `tools/pack_sprites.py` | 立繪打包（建置時自動執行） |

## 屬性晶片圖示（2026-12-14）

屬性晶片讀的是記憶卡上冒險寫的 `BATTLE.BIN`。冒險的圖片包加了對戰背景後變成 29 張、2.44 MB，舊程式要求張數完全相同、上限 0.98 MB，整包拒用，屬性就改用文字顯示。現在 `main/battle_images.h` 與冒險同步，`battle_gfx.c` 只要求張數不少於自己需要的（屬性晶片在包的最前面），上限 4 MB，冒險以後再加圖也不會再失效。
