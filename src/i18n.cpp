#include "i18n.h"
// Modified by OpenCode: World Clock + Setting Page features

const LangStrings STR[LANG_COUNT] = {
  // -------- English --------
  {
    // Top bar titles (7)
    "OVERVIEW", "MENU", "SYSTEM", "TRACKER", "BATTERY", "WI-FI", "WORLD CLOCK",
    // Footer hints: left (4) & right (6)
    "A:NEXT B:MENU", "A:NEXT B:OK", "A:NEXT B:MENU", "B:MENU",
    "HOLD A:BL B:SLP", "HOLD A:BL", "1s HOLD A:BL", "HOLD A:SAVE",
    "ADC HOLD A:BL", "HOLD A:RETRY", "A:NEXT B:MENU", "B:MENU",
    // World Clock header labels (3) + NTP waiting (1)
    "CITY", "TIME", "OFFSET", "Waiting for NTP sync...",
    // Setting page (13)
    "SETTING", "A:ADJ B:SAVE&EXIT", "B:MENU", "SETTING", "System configuration",
    "BACKLIGHT", "SLEEP MODE", "TIMEZONE", "CACHE INTERVAL", "SAVE & RETURN",
    "NIGHT", "LIGHT", "DEEP",
    // Overview labels (5)
    "TEMP", "HEAP", "BAT", "CPU TRACE", "UP %s  BL:%u%%",
    // Menu items
    "OVERVIEW", "CPU trace & live stats",
    "SYSTEM",   "CPU, temp, heap & PSRAM",
    "TRACKER",  "Link, cache & IO monitor",
    "BATTERY",  "Voltage, ADC & charge",
    "WI-FI",    "SSID, IP, RSSI & web",
    "WORLD CLOCK", "World Clock",
    "LANG",     "English / 繁體中文",
    "EN",
    // System summary
    "UP %s  BAT %.2fV (%d%%)  BL:%u",
    // Tracker page
    "LINK STATUS", "LITTLEFS CACHE", "INPUTS & DISPLAY",
    "ONLINE", "OFFLINE", "Offline fallback", "RSSI: %d dBm",
    "UNMOUNTED", "SAVED", "LOADED", "EMPTY",
    "%lus ago #%lu", "Restored on boot", "Awaiting write",
    "A (IO14): LOW", "A (IO14): HIGH",
    "B (IO0):  LOW", "B (IO0):  HIGH",
    "BL:%u/255 P%u  MODE:%s", "NIGHT", "DIM", "ACTIVE",
    // Battery page
    "PIN: GPIO1", "DIV: %.2fx",
    "VOLTAGE", "CHARGE", "RANGE", "STATE", "RAW ADC",
    "USB/HIGH", "GOOD", "LOW", "CRITICAL",
    // Wi-Fi page
    "STATUS", "SSID", "IP", "RSSI", "WEB",
    "CONNECTED", "DISCONNECTED",
    "Hold A+B (2s) -> Setup AP",
    "GOOD", "FAIR", "WEAK",
    // Status overlays
    "STARTING", "Connecting to saved Wi-Fi...", "AP fallback: T-Display-S3-Setup",
    "WI-FI PORTAL", "AP: T-Display-S3-Setup", "IP: 192.168.4.1 (120s)",
    "SLEEP MODE", "Press A (IO14) to wake", "Light sleep...", "Deep sleep...",
    // Toasts
    "BL P%u (%u%%)", "SAVED #%lu", "WIFI RETRY", "NTP SYNC...", "NTP SYNCED", "SLEEP",
    // Remote Control Guide
    "REMOTE", "A:TAB B:MENU", "HOLD A:BL",
    "REMOTE", "Connect & web guide",
    "HOW TO CONNECT", "HOW TO USE", "LAN ONLY",
    "ONLINE Port 80", "OFFLINE AP Setup",
    "URL", "AP",
    "1. Join Wi-Fi: %s",
    "2. Open: http://%s",
    "3. Offline? Hold A+B 2s (AP)",
    "1. Hold A+B (2s) -> Setup AP",
    "2. Join AP: T-Display-S3-Setup",
    "3. Open 192.168.4.1 -> Wi-Fi",
    "A: Controls tab  B: Menu",
    "Live: CPU, temp, heap, PSRAM, bat",
    "Light: P1-P4 slider & sleep mode",
    "Run: Save cache, NTP, reconnect",
    "Cfg: Lang, TZ offset, cache sec",
    "Night mode: web & buttons wake",
    "Light/Deep: press A (IO14) wake"
  },
  // -------- Traditional Chinese (100% covered by cjk_font12.h 110 glyphs) --------
  {
    // Top bar titles (7)
    "總覽", "選單", "系統監控", "追蹤器", "電池監控", "Wi-Fi 設定", "世界時鐘",
    // Footer hints: left (4) & right (6)
    "A:下頁 B:選單", "A:下項 B:選取", "A:下頁 B:選單", "B:選單",
    "長A:亮度 長B:待機", "長A:亮度", "1秒更新 長A:亮度", "長A:儲存",
    "ADC即時 長A:亮度", "長A:連線", "A鍵: 下頁 B:選單", "B:選單",
    // World Clock header labels (3) + NTP waiting (1)
    "城市", "時間", "時差", "等待 NTP 同步...",
    // Setting page (13)
    "設定", "A:調整 B:儲存離開", "B:選單", "設定", "系統配置",
    "背光亮度", "待機模式", "時區偏移", "快取間隔", "儲存並返回",
    "夜間", "淺眠", "深眠",
    // Overview labels (5)
    "溫度", "記憶體", "電池", "CPU 曲線", "運行 %s 亮度:%u%%",
    // Menu items
    "總覽",  "即時監控與 CPU 曲線",
    "系統",  "CPU 溫度 記憶體 PSRAM",
    "追蹤",  "連線 離線快取 按鍵監控",
    "電池",  "電壓 ADC 原始值 電量",
    "Wi-Fi", "SSID IP 訊號 網頁設定",
    "世界時鐘", "城市時間",
    "語言",  "繁體中文 / English", "繁中",
    // System summary
    "運行 %s 電池 %.2fV %d%% 亮度:%u",
    // Tracker page
    "連線狀態", "離線快取", "按鍵與背光",
    "已連線", "離線", "離線快取備援", "訊號: %d dBm",
    "未掛載", "已儲存", "已載入", "空白",
    "%lu 秒前 #%lu", "開機已還原", "等待寫入",
    "A鍵(14): 按下", "A鍵(14): 放開",
    "B鍵(0):  按下", "B鍵(0):  放開",
    "背光:%u/255 P%u 模式:%s", "夜間", "調暗", "正常",
    // Battery page
    "腳位: GPIO1", "分壓: %.2fx",
    "電壓", "電量", "範圍", "狀態", "原始值",
    "USB/偏高", "良好", "偏低", "危急",
    // Wi-Fi page
    "狀態", "網路", "IP", "訊號", "網頁",
    "已連線", "未連線",
    "長按 A+B 2秒開啟熱點",
    "良好", "普通", "偏弱",
    // Status overlays
    "啟動中", "正在連線至已儲存 Wi-Fi...", "備用熱點: T-Display-S3-Setup",
    "Wi-Fi 門戶", "熱點: T-Display-S3-Setup", "IP: 192.168.4.1 (120秒)",
    "待機模式", "按 A 鍵開啟", "Light 待機中...", "Deep 待機中...",
    // Toasts
    "亮度 P%u (%u%%)", "已儲存 #%lu", "Wi-Fi 連線中", "NTP 更新中", "NTP 已更新", "已待機",
    // Remote Control Guide
    "網頁控", "A:下頁 B:選單", "長A:亮度",
    "網頁控", "連線與網頁控項",
    "連線設定", "網頁控項", "LAN",
    "已連線 Port 80", "離線 熱點備援",
    "網頁", "熱點",
    "1. 連至 Wi-Fi: %s",
    "2. 開啟: http://%s",
    "3. 未連線: 長按 A+B 2秒",
    "1. 長按 A+B 2秒開啟門戶",
    "2. 連熱點: T-Display-S3-Setup",
    "3. 開 192.168.4.1 設定 Wi-Fi",
    "A鍵: 控項頁  B鍵: 選單",
    "狀態: 監控 CPU 溫 記憶體 電池",
    "亮度: 調光 P1-P4 / 待機模式",
    "儲存: 快取 / NTP 更新 / 連線",
    "設定: 語言 / NTP TZ / 快取秒",
    "夜間待機: 網頁與按鍵開啟",
    "Light/Deep 待機: 按 A鍵 開啟"
  }
};

// World Clock city names per language: [lang][cityId]
const char* const WC_CITY_NAME[LANG_COUNT][WC_CATALOG_COUNT] = {
  // English
  {
    "Hong Kong", "Tokyo", "London", "New York", "Sydney", "Dubai", "Paris",
    "Los Angeles", "Taipei", "Singapore", "Seoul", "Bangkok", "Berlin",
    "Chicago", "San Francisco", "UTC"
  },
  // Traditional Chinese
  {
    "香港", "東京", "倫敦", "紐約", "悉尼", "杜拜", "巴黎",
    "洛杉磯", "台北", "新加坡", "首爾", "曼谷", "柏林",
    "芝加哥", "舊金山", "UTC"
  }
};
