# Change Log

## [Unreleased] — Setting Page 新增與繁體中文修正

### 變更
- `src/app_state.h`
  - 新增 `VIEW_SETTING` 檢視 ID（Menu-only 頁面）
  - 新增 `MENU_IDX_SETTING` 選單索引，`MENU_ITEM_COUNT` 由 8 改為 9
  - 新增 `settingSel` 外部變數（選中設定列索引）
- `src/i18n.h`
  - `LangStrings` 新增 `tSetting` 標題欄、`fSettingL`/`fSettingR` 页腳提示、`mSettingTitle`/`mSettingDesc` 選單項目
  - 新增設定欄位字串：`stBacklight`、`stSleepMode`、`stTimezone`、`stCacheInterval`、`stSaveReturn`、`stSleepNight`、`stSleepLight`、`stSleepDeep`
- `src/i18n.cpp`
  - 英文與繁體中文新增 SETTING 頂部標題、選單標題與描述、页腳提示、設定欄位字串
- `src/ui/ui_pages.h`
  - 新增 `drawViewSetting()` 声明
- `src/ui/ui_pages.cpp`
  - 新增 Setting Page 繪製：背光亮度、待機模式、時區偏移、快取間隔、儲存並返回 5 個設定列
  - A 鍵短按調整選中設定值，B 鍵儲存並返回選單
- `src/ui/ui_common.cpp`
  - `menuAccent()`、`menuTitle()`、`menuDesc()`、`menuTarget()` 新增 SETTING 分支
  - `drawCurrentFooter()`、`lcdDrawCurrentView()` 新增 SETTING 檢視分支
- `src/input.cpp`
  - Setting Page 下 A 鍵短按調整設定值（背光 +16、待機模式循環、時區 +30 分、快取間隔循環）；B 鍵儲存設定並返回選單

### 原因
使用者要求新增 Setting Page，可在設備上直接調整背光、待機模式、時區與快取間隔；並修正繁體中文翻譯完整性。

### 驗證
- PlatformIO 建置成功：Flash 17.8%（1167805/6553600 位元組），RAM 15.8%（51788/327680 位元組）
- 無編譯錯誤

### 假設
- 設定值即時生效（背光、待機模式、時區、快取間隔），B 鍵離開 Setting Page 時呼叫 `saveConfig()` 持久化
- 時區偏移以分鐘為單位，範圍 -720..840（UTC-12 至 UTC+14）

---

## [Unreleased] — World Clock 功能新增

### 變更
- `src/app_state.h`
  - 新增 `VIEW_WORLD_CLOCK` 檢視 ID（Menu-only 頁面）
  - 新增 `MENU_IDX_WORLD_CLOCK` 選單索引，`MENU_ITEM_COUNT` 由 7 改為 8
- `src/i18n.h`
  - `LangStrings` 新增 `tWorldClock` 標題欄、`fWcL`/`fWcR` 页腳提示、`mWcTitle`/`mWcDesc` 選單項目
- `src/i18n.cpp`
  - 英文與繁體中文新增 WORLD CLOCK 頂部標題、選單標題與描述、页腳提示
- `src/ui/ui_pages.h`
  - 新增 `drawViewWorldClock()` 與 `nextWorldCity()` 声明
- `src/ui/ui_pages.cpp`
  - 新增 World Clock 頁面繪製：顯示 5 個城市的本地時間與 UTC 偏移，白天/夜間指示點，每秒自動更新
  - A 鍵短按切換下一個城市
- `src/ui/ui_common.cpp`
  - `menuAccent()`、`menuTitle()`、`menuDesc()`、`menuTarget()` 新增 WORLD CLOCK 分支
  - `drawCurrentFooter()`、`lcdDrawCurrentView()` 新增 WORLD CLOCK 檢視分支
- `src/input.cpp`
  - World Clock 檢視下 A 鍵短按呼叫 `nextWorldCity()` 切換城市

### 原因
使用者要求新增 World Clock 功能，可查看多個城市的本地時間與 UTC 偏移。

### 驗證
- PlatformIO 建置成功：Flash 17.8%（1167505/6553600 位元組），RAM 15.8%（51788/327680 位元組）
- 無編譯錯誤（僅現有 main.cpp 與 WiFiManager 的預先存在警告）

### 假設
- NTP 時間已同步（`nowSec >= VALID_EPOCH_MIN`）才顯示時間，否則顯示 "Waiting for NTP sync..."
- 白天/夜間指示以 06:00–17:59 為白天（`WorldCityTime.isDay`）
- 顯示 5 個城市列表，選定城市置頂並反白

---

## [Unreleased] — LCD 橫向旋轉修正

### 變更
- `src/main.cpp`
  - `LCD_WIDTH` 由 170 改為 320，`LCD_HEIGHT` 由 320 改為 170（交換垂直/橫向尺寸）
  - LCD 初始化 MADCTL (0x36) 由 `0x00` 改為 `0x60`（MV=1 交換 X/Y 定址，MY=1 修正垂直順序），使螢幕以橫向 (320×170) 顯示

### 原因
使用者回報螢幕顯示為直向（'直看的'），且垂直/橫向方向反轉，需改為橫向顯示。

### 驗證
- PlatformIO 建置成功：Flash 16.9%，RAM 15.2%
- 上傳失敗：COM3 被 Serial Monitor 佔用 (PermissionError)，需關閉 Serial Monitor 後再執行 `platformio run -t upload`

### 假設
- LCD 面板為 ST7789 170×320，旋轉後以 320×170 橫向顯示；MADCTL `0x60` 為該面板常見橫向設定，實際方向依實體面板朝向可能需微調 (0x20 / 0x60 / 0xA0 / 0xE0 之一)
