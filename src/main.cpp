/**
 * LILYGO T-Display-S3 Real-Time Tracker & LAN Control Firmware
 * Default view: Menu (VIEW_MENU, 1/6)
 * Menu-only view: Remote Control Guide (VIEW_REMOTE, tabs 1/2 & 2/2)
 * Wake pin (Light/Deep sleep): BUTTON_A (GPIO14 / RTC_GPIO14)
 */

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <time.h>
#include "esp_sleep.h"
#include "driver/rtc_io.h"
#include "driver/gpio.h"
#include "soc/soc.h"
#include "soc/gpio_reg.h"

#if __has_include("cjk_font12.h")
  #include "cjk_font12.h"
  #define HAS_CJK_FONT 1
#else
  #define HAS_CJK_FONT 0
#endif

// ========================= Pins & Constants =========================
constexpr gpio_num_t PIN_BTN_A  = GPIO_NUM_14;  // RTC_GPIO14 (wake pin)
constexpr gpio_num_t PIN_BTN_B  = GPIO_NUM_0;
constexpr gpio_num_t PIN_BL     = GPIO_NUM_38;
constexpr gpio_num_t PIN_LCD_PW = GPIO_NUM_15;
constexpr gpio_num_t PIN_LCD_CS = GPIO_NUM_6;
constexpr gpio_num_t PIN_LCD_DC = GPIO_NUM_7;
constexpr gpio_num_t PIN_LCD_WR = GPIO_NUM_8;
constexpr gpio_num_t PIN_LCD_RD = GPIO_NUM_9;
constexpr gpio_num_t PIN_LCD_RS = GPIO_NUM_5;
constexpr gpio_num_t PIN_D0 = GPIO_NUM_39, PIN_D1 = GPIO_NUM_40;
constexpr gpio_num_t PIN_D2 = GPIO_NUM_41, PIN_D3 = GPIO_NUM_42;
constexpr gpio_num_t PIN_D4 = GPIO_NUM_45, PIN_D5 = GPIO_NUM_46;
constexpr gpio_num_t PIN_D6 = GPIO_NUM_47, PIN_D7 = GPIO_NUM_48;

constexpr gpio_num_t PIN_BAT_ADC = GPIO_NUM_1;
constexpr float BAT_DIVIDER      = 1.0f;  // Adjust if using onboard divider
constexpr float BAT_V_MIN        = 3.0f;
constexpr float BAT_V_MAX        = 4.2f;

constexpr const char* NTP_1      = "pool.ntp.org";
constexpr const char* NTP_2      = "time.google.com";
constexpr const char* NTP_3      = "stdtime.gov.hk";
constexpr time_t EPOCH_FLOOR     = 1700000000L;

constexpr uint16_t SCR_W         = 320;
constexpr uint16_t SCR_H         = 170;
constexpr uint16_t SCR_OX        = 0;
constexpr uint16_t SCR_OY        = 35;

// RGB565 Palette
constexpr uint16_t C_BG          = 0x0000;
constexpr uint16_t C_PANEL       = 0x10A3;
constexpr uint16_t C_PANEL_HI    = 0x1946;
constexpr uint16_t C_BORDER      = 0x29A7;
constexpr uint16_t C_TRACK       = 0x18C3;
constexpr uint16_t C_TEXT        = 0xFFFF;
constexpr uint16_t C_DIM         = 0xAD55;
constexpr uint16_t C_MUTE        = 0x6B4D;
constexpr uint16_t C_CYAN        = 0x06FF;
constexpr uint16_t C_BLUE        = 0x44BF;
constexpr uint16_t C_GREEN       = 0x2F4B;
constexpr uint16_t C_AMBER       = 0xFDE0;
constexpr uint16_t C_RED         = 0xF986;
constexpr uint16_t C_PURPLE      = 0xB39F;
constexpr uint16_t C_ORANGE      = 0xFBA0;
constexpr uint16_t C_TEAL        = 0x0758;  // Remote Guide accent

// ========================= Localization (119 fields) =========================
enum LangID : uint8_t { LANG_EN = 0, LANG_ZH_TW = 1, LANG_COUNT };
LangID currentLang = LANG_EN;

struct LangStrings {
  const char *tOverview, *tMenu, *tSystem, *tTracker, *tBattery, *tWifi;
  const char *fOverviewL, *fMenuL, *fNavL;
  const char *fMenuR, *fOvR, *fSysR, *fTrkR, *fBatR, *fWifiR;
  const char *lblTemp, *lblHeap, *lblBat, *lblCpuTrace, *ovTraceRightFmt;
  const char *mOvT, *mOvD, *mSysT, *mSysD, *mTrkT, *mTrkD;
  const char *mBatT, *mBatD, *mWifiT, *mWifiD, *mLangT, *mLangD, *langBadge;
  const char *sysSummaryFmt;
  const char *trkLinkT, *trkCacheT, *trkInputT;
  const char *online, *offline, *offlineFb, *trkRssiFmt;
  const char *cacheErr, *cacheSaved, *cacheLoaded, *cacheEmpty;
  const char *trkSavedFmt, *trkRestored, *trkAwait;
  const char *btnALo, *btnAHi, *btnBLo, *btnBHi;
  const char *trkBlFmt, *modeNight, *modeDim, *modeActive;
  const char *batPin, *batDivFmt, *batVolt, *batCharge, *batRange, *batState, *batRaw;
  const char *batHigh, *batGood, *batLow, *batCrit;
  const char *wStat, *wSsid, *wIp, *wRssi, *wWeb, *wConn, *wDisc, *wPortalHint;
  const char *sigGood, *sigFair, *sigWeak;
  const char *bootT, *boot1, *boot2, *portalT, *portal1, *portal2;
  const char *sleepT, *sleepWake, *sleepLight, *sleepDeep;
  const char *toastBl, *toastSave, *toastRetry, *toastNtp, *toastNtpOk, *toastSleep;
  // Remote Control Guide (Menu-only, 25 fields)
  const char *tRemote, *fRemoteL, *fRemoteR, *mRemoteT, *mRemoteD;
  const char *rmtTab1T, *rmtTab2T, *rmtTab2Badge, *rmtLinkOn, *rmtLinkOff;
  const char *rmtUrlLbl, *rmtApLbl;
  const char *rmtOn1, *rmtOn2, *rmtOn3, *rmtOff1, *rmtOff2, *rmtOff3, *rmtNote;
  const char *rmtUse1, *rmtUse2, *rmtUse3, *rmtUse4, *rmtUse5, *rmtUse6;
};

const LangStrings STR[LANG_COUNT] = {
  {
    "OVERVIEW","MENU","SYSTEM","TRACKER","BATTERY","WI-FI",
    "A:NEXT B:MENU","A:NEXT B:OK","A:NEXT B:MENU",
    "HOLD A:BL B:SLP","HOLD A:BL","1s HOLD A:BL","HOLD A:SAVE","ADC HOLD A:BL","HOLD A:RETRY",
    "TEMP","HEAP","BAT","CPU TRACE","UP %s  BL:%u%%",
    "OVERVIEW","CPU trace & live stats",
    "SYSTEM","CPU, temp, heap & PSRAM",
    "TRACKER","Link, cache & IO monitor",
    "BATTERY","Voltage, ADC & charge",
    "WI-FI","SSID, IP, RSSI & web",
    "LANG","English / 繁體中文","EN",
    "UP %s  BAT %.2fV (%d%%)  BL:%u",
    "LINK STATUS","LITTLEFS CACHE","INPUTS & DISPLAY",
    "ONLINE","OFFLINE","Offline fallback","RSSI: %d dBm",
    "UNMOUNTED","SAVED","LOADED","EMPTY",
    "%lus ago #%lu","Restored on boot","Awaiting write",
    "A (IO14): LOW","A (IO14): HIGH","B (IO0):  LOW","B (IO0):  HIGH",
    "BL:%u/255 P%u  MODE:%s","NIGHT","DIM","ACTIVE",
    "PIN: GPIO1","DIV: %.2fx","VOLTAGE","CHARGE","RANGE","STATE","RAW ADC",
    "USB/HIGH","GOOD","LOW","CRITICAL",
    "STATUS","SSID","IP","RSSI","WEB","CONNECTED","DISCONNECTED",
    "Hold A+B (2s) -> Setup AP","GOOD","FAIR","WEAK",
    "STARTING","Connecting to saved Wi-Fi...","AP fallback: T-Display-S3-Setup",
    "WI-FI PORTAL","AP: T-Display-S3-Setup","IP: 192.168.4.1 (120s)",
    "SLEEP MODE","Press A (IO14) to wake","Light sleep...","Deep sleep...",
    "BL P%u (%u%%)","SAVED #%lu","WIFI RETRY","NTP SYNC...","NTP SYNCED","SLEEP",
    "REMOTE","A:TAB B:MENU","HOLD A:BL","REMOTE","Connect & web guide",
    "HOW TO CONNECT","HOW TO USE","LAN ONLY","ONLINE Port 80","OFFLINE AP Setup",
    "URL","AP",
    "1. Join Wi-Fi: %s","2. Open: http://%s","3. Offline? Hold A+B 2s (AP)",
    "1. Hold A+B (2s) -> Setup AP","2. Join AP: T-Display-S3-Setup","3. Open 192.168.4.1 -> Wi-Fi",
    "A: Controls tab  B: Menu",
    "Live: CPU, temp, heap, PSRAM, bat","Light: P1-P4 slider & sleep mode",
    "Run: Save cache, NTP, reconnect","Cfg: Lang, TZ offset, cache sec",
    "Night mode: web & buttons wake","Light/Deep: press A (IO14) wake"
  },
  {
    "總覽","選單","系統監控","追蹤器","電池監控","Wi-Fi 設定",
    "A:下頁 B:選單","A:下項 B:選取","A:下頁 B:選單",
    "長A:亮度 長B:待機","長A:亮度","1秒更新 長A:亮度","長A:儲存","ADC即時 長A:亮度","長A:連線",
    "溫度","記憶體","電池","CPU 曲線","運行 %s 亮度:%u%%",
    "總覽","即時監控與 CPU 曲線",
    "系統","CPU 溫度 記憶體 PSRAM",
    "追蹤","連線 離線快取 按鍵監控",
    "電池","電壓 ADC 原始值 電量",
    "Wi-Fi","SSID IP 訊號 網頁設定",
    "語言","繁體中文 / English","繁中",
    "運行 %s 電池 %.2fV %d%% 亮度:%u",
    "連線狀態","離線快取","按鍵與背光",
    "已連線","離線","離線快取備援","訊號: %d dBm",
    "未掛載","已儲存","已載入","空白",
    "%lu 秒前 #%lu","開機已還原","等待寫入",
    "A鍵(14): 按下","A鍵(14): 放開","B鍵(0):  按下","B鍵(0):  放開",
    "背光:%u/255 P%u 模式:%s","夜間","調暗","正常",
    "腳位: GPIO1","分壓: %.2fx","電壓","電量","範圍","狀態","原始值",
    "USB/偏高","良好","偏低","危急",
    "狀態","網路","IP","訊號","網頁","已連線","未連線",
    "長按 A+B 2秒開啟熱點","良好","普通","偏弱",
    "啟動中","正在連線至已儲存 Wi-Fi...","備用熱點: T-Display-S3-Setup",
    "Wi-Fi 門戶","熱點: T-Display-S3-Setup","IP: 192.168.4.1 (120秒)",
    "待機模式","按 A 鍵開啟","Light 待機中...","Deep 待機中...",
    "亮度 P%u (%u%%)","已儲存 #%lu","Wi-Fi 連線中","NTP 更新中","NTP 已更新","已待機",
    "網頁控","A:下頁 B:選單","長A:亮度","網頁控","連線與網頁控項",
    "連線設定","網頁控項","LAN","已連線 Port 80","離線 熱點備援",
    "網頁","熱點",
    "1. 連至 Wi-Fi: %s","2. 開啟: http://%s","3. 未連線: 長按 A+B 2秒",
    "1. 長按 A+B 2秒開啟門戶","2. 連熱點: T-Display-S3-Setup","3. 開 192.168.4.1 設定 Wi-Fi",
    "A鍵: 控項頁  B鍵: 選單",
    "狀態: 監控 CPU 溫 記憶體 電池","亮度: 調光 P1-P4 / 待機模式",
    "儲存: 快取 / NTP 更新 / 連線","設定: 語言 / NTP TZ / 快取秒",
    "夜間待機: 網頁與按鍵開啟","Light/Deep 待機: 按 A鍵 開啟"
  }
};

// ========================= Views, Menu & Config =========================
enum ViewID : uint8_t {
  VIEW_MENU = 0,
  VIEW_OVERVIEW,
  VIEW_SYSTEM,
  VIEW_TRACKER,
  VIEW_BATTERY,
  VIEW_WIFI,
  VIEW_CYCLE_COUNT,              // 6 views in A-key rotation
  VIEW_REMOTE = VIEW_CYCLE_COUNT // Excluded from A-key rotation; Menu-only
};

enum MenuIndex : uint8_t {
  MENU_OVERVIEW = 0,
  MENU_SYSTEM,
  MENU_TRACKER,
  MENU_BATTERY,
  MENU_WIFI,
  MENU_REMOTE,
  MENU_LANG,
  MENU_ITEM_COUNT                // 7 total menu rows
};

enum SleepMode : uint8_t { SLEEP_NIGHT = 0, SLEEP_LIGHT = 1, SLEEP_DEEP = 2 };

struct AppConfig {
  uint8_t  blPresetIdx;
  uint8_t  blPresets[4];
  uint8_t  blDim;
  uint16_t dimSec;
  uint16_t sleepSec;
  uint8_t  sleepMode;
  int16_t  tzMin;
  uint16_t cacheSec;
};

AppConfig cfg = { 3, {64, 140, 200, 255}, 45, 15, 0, SLEEP_NIGHT, 480, 60 };

constexpr uint8_t MENU_VISIBLE = 6;
ViewID  currentView = VIEW_MENU;
uint8_t menuSel = 0, prevMenuSel = 0;
uint8_t menuTop = 0, prevMenuTop = 0;
uint8_t remoteTab = 0;           // 0 = Connect (1/2), 1 = How to use (2/2)

// Input state
bool rawA = HIGH, rawB = HIGH, btnA = HIGH, btnB = HIGH;
uint32_t debA = 0, debB = 0, pressA = 0, pressB = 0, abStart = 0;
bool longA = false, longB = false, abActive = false, abFired = false;
bool skipRelA = false, skipRelB = false;

// Telemetry & runtime state
uint8_t  blLevel = 255;
bool     nightOff = false;
uint32_t lastActivityMs = 0;
float    cpuLoad = 0.0f, tempC = 0.0f, batV = 0.0f;
uint32_t heapFree = 0, heapTotal = 0, psramFree = 0, psramTotal = 0;
int      batPct = 0;
uint16_t batRaw = 0;

constexpr uint8_t HIST_LEN = 48;
uint8_t  cpuHist[HIST_LEN] = {0};
uint8_t  histIdx = 0, histCount = 0;
uint32_t busyUs = 0, winStartMs = 0;

bool     fsOk = false, cacheLoaded = false, cacheSaved = false;
uint32_t lastSaveMs = 0, saveCount = 0;
time_t   saveEpoch = 0, ntpEpoch = 0;
bool     prevWifi = false, ntpPending = false, ntpDone = false;

WiFiManager wifiMgr;
WebServer   httpSrv(80);
bool        webUp = false;
bool        reqPortal = false, reqReconnect = false, reqSleep = false;
uint32_t    deferMs = 0;

bool     fullRedraw = true;
bool     lastBarWifi = false;
int      lastBarBat = -1, lastBarSec = -2;
char     toastMsg[48] = {0};
uint16_t toastCol = C_GREEN;
uint32_t toastEndMs = 0;
bool     toastOn = false;

// ========================= ASCII Font Table Placeholder =========================
// Keep your existing `const uint8_t font5x7[95][7] = { ... };` table here.
extern const uint8_t font5x7[95][7];

// ========================= Compact LAN Web Panel (No CDN) =========================
static const char PANEL_HTML[] PROGMEM = R"html(
<!DOCTYPE html>
<html lang="zh-Hant"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>T-Display-S3 Panel</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0e1116;color:#e5ebf2;font:14px system-ui,sans-serif;padding:12px;max-width:740px;margin:auto}
header{display:flex;justify-content:space-between;align-items:center;padding-bottom:10px;border-bottom:1px solid #263040;margin-bottom:12px;flex-wrap:wrap;gap:6px}
.dot{display:inline-block;width:9px;height:9px;border-radius:50%;background:#ef5350;margin-right:6px}.dot.on{background:#34d399}
.dim{color:#8c9cb0;font-size:12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:8px;margin-bottom:10px}
.box{background:#161c26;border:1px solid #263040;border-radius:7px;padding:10px}
.big{font-size:19px;font-weight:700;margin-top:2px}
.meter{height:5px;background:#222b38;border-radius:3px;margin-top:6px;overflow:hidden}.meter>i{display:block;height:100%}
.bars{display:flex;align-items:flex-end;gap:2px;height:56px;padding-top:6px}.bars>b{flex:1;background:#38bdf8;min-height:1px}
.row{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px;align-items:center}
button{background:#212c3c;color:#e5ebf2;border:1px solid #303f54;border-radius:5px;padding:6px 10px;cursor:pointer}
button.on{background:#2563eb;border-color:#2563eb}
button.alt{border-color:#ef5350;color:#fca5a5}
label{display:flex;flex-direction:column;font-size:11px;color:#8c9cb0;gap:3px;flex:1;min-width:105px}
input,select{background:#0e1218;color:#e5ebf2;border:1px solid #303f54;border-radius:4px;padding:5px}
#note{font-size:12px;color:#34d399;min-height:16px;margin-top:6px}
</style></head><body>
<header>
  <div><b><i id="wd" class="dot"></i>T-Display-S3</b><div id="ni" class="dim">Loading...</div></div>
  <div style="text-align:right"><div id="clk" style="color:#38bdf8;font-weight:600">--:--:--</div><div id="up" class="dim">UP --:--:--</div></div>
</header>
<section class="grid">
  <div class="box"><div class="dim">CPU</div><div id="vc" class="big">--%</div><div class="meter"><i id="mc"></i></div></div>
  <div class="box"><div class="dim">TEMP</div><div id="vt" class="big">--C</div><div class="meter"><i id="mt" style="background:#fbbf24"></i></div></div>
  <div class="box"><div class="dim">HEAP</div><div id="vh" class="big">--K</div><div id="sh" class="dim"></div><div class="meter"><i id="mh" style="background:#a78bfa"></i></div></div>
  <div class="box"><div class="dim">PSRAM</div><div id="vp" class="big">--K</div><div id="sp" class="dim"></div><div class="meter"><i id="mp" style="background:#fb923c"></i></div></div>
  <div class="box"><div class="dim">BATTERY</div><div id="vb" class="big">--V</div><div id="sb" class="dim"></div><div class="meter"><i id="mb"></i></div></div>
  <div class="box"><div class="dim">CACHE</div><div id="vk" class="big">--</div><div id="sk" class="dim"></div></div>
</section>
<section class="box" style="margin-bottom:10px"><div class="dim">CPU TRACE (48)</div><div id="ch" class="bars"></div></section>
<section class="box" style="margin-bottom:10px">
  <div class="dim">CONTROLS</div>
  <div class="row">
    <button onclick="send('save')">Save Cache</button>
    <button onclick="send('ntp')">Sync NTP</button>
    <button onclick="send('reconnect')">Reconnect</button>
    <button onclick="send('lang')">EN/繁中</button>
    <button onclick="send('wake')">Wake</button>
    <button onclick="send('sleep')">Sleep</button>
    <button class="alt" onclick="if(confirm('Start Setup AP?'))send('portal')">Setup AP</button>
  </div>
  <div class="row">
    <span class="dim">BL <b id="blv">--</b>/255</span>
    <button id="bp0" onclick="preset(0)">P1</button>
    <button id="bp1" onclick="preset(1)">P2</button>
    <button id="bp2" onclick="preset(2)">P3</button>
    <button id="bp3" onclick="preset(3)">P4</button>
    <input id="bs" type="range" min="15" max="255" style="flex:1;min-width:120px" oninput="slide(this.value,0)" onchange="slide(this.value,1)">
  </div>
  <div id="note"></div>
</section>
<section class="box">
  <div class="dim">CONFIG (/config.json)</div>
  <form onsubmit="putCfg(event)">
    <div class="row">
      <label>P1<input id="p0" type="number" min="15" max="255"></label>
      <label>P2<input id="p1" type="number" min="15" max="255"></label>
      <label>P3<input id="p2" type="number" min="15" max="255"></label>
      <label>P4<input id="p3" type="number" min="15" max="255"></label>
    </div>
    <div class="row">
      <label>Dim<input id="dm" type="number" min="0" max="255"></label>
      <label>Dim s<input id="ds" type="number" min="0" max="3600"></label>
      <label>Sleep s<input id="ss" type="number" min="0" max="86400"></label>
      <label>Mode<select id="sm"><option value="0">0 Night</option><option value="1">1 Light</option><option value="2">2 Deep</option></select></label>
    </div>
    <div class="row">
      <label>TZ min<input id="tz" type="number" min="-720" max="840"></label>
      <label>Cache s<input id="cs" type="number" min="30" max="600"></label>
      <button class="on" type="submit" style="align-self:flex-end">Save</button>
    </div>
  </form>
</section>
<script>
const g=i=>document.getElementById(i);
const msg=(t,ok=1)=>{g('note').style.color=ok?'#34d399':'#fbbf24';g('note').textContent=t;};
async function send(cmd,q=''){
  try{const j=await (await fetch('/api/action?cmd='+cmd+q,{method:'POST'})).json();msg(j.msg||cmd,j.ok);if(cmd!='portal'&&cmd!='sleep')setTimeout(poll,300);}
  catch(e){msg('Error',0);}
}
const preset=i=>send('bl','&preset='+i);
function slide(v,s){g('blv').textContent=v;fetch('/api/action?cmd=bl&level='+v+'&save='+s,{method:'POST'});}
async function getCfg(){
  const c=await (await fetch('/api/config')).json();
  for(let i=0;i<4;i++)g('p'+i).value=c.presets[i];
  g('dm').value=c.dim;g('ds').value=c.dim_sec;g('ss').value=c.sleep_sec;
  g('sm').value=c.sleep_mode;g('tz').value=c.tz_min;g('cs').value=c.cache_sec;
}
async function putCfg(e){
  e.preventDefault();
  const b=new URLSearchParams({p0:g('p0').value,p1:g('p1').value,p2:g('p2').value,p3:g('p3').value,
    dim:g('dm').value,dim_sec:g('ds').value,sleep_sec:g('ss').value,sleep_mode:g('sm').value,tz_min:g('tz').value,cache_sec:g('cs').value});
  const j=await (await fetch('/api/config',{method:'POST',body:b})).json();
  msg(j.ok?'Saved':'Failed',j.ok);poll();
}
async function poll(){
  try{
    const s=await (await fetch('/api/status')).json();
    g('wd').className='dot'+(s.wifi?' on':'');
    g('ni').textContent=(s.wifi?s.ssid+' | '+s.ip+' | '+s.rssi+'dBm':'Offline')+' | '+s.lang;
    g('clk').textContent=s.time_str||'--:--:--';g('up').textContent='UP '+s.uptime;
    g('vc').textContent=s.cpu.toFixed(1)+'%';g('mc').style.width=Math.min(100,s.cpu)+'%';
    g('mc').style.background=s.cpu>=80?'#ef5350':s.cpu>=50?'#fbbf24':'#38bdf8';
    g('vt').textContent=s.temp.toFixed(1)+'C';g('mt').style.width=Math.max(0,Math.min(100,(s.temp-10)/70*100))+'%';
    g('vh').textContent=Math.round(s.heap_free/1024)+'K';g('sh').textContent='of '+Math.round(s.heap_total/1024)+'K';
    g('mh').style.width=(s.heap_total?(1-s.heap_free/s.heap_total)*100:0)+'%';
    g('vp').textContent=s.psram_total?Math.round(s.psram_free/1024)+'K':'N/A';
    g('sp').textContent=s.psram_total?'of '+Math.round(s.psram_total/1024)+'K':'';
    g('mp').style.width=(s.psram_total?(1-s.psram_free/s.psram_total)*100:0)+'%';
    g('vb').textContent=s.bat_v.toFixed(2)+'V';g('sb').textContent=s.bat_pct+'% | ADC '+s.bat_raw;
    g('mb').style.width=s.bat_pct+'%';g('mb').style.background=s.bat_pct<20?'#ef5350':s.bat_pct<45?'#fbbf24':'#34d399';
    g('vk').textContent=s.fs?'#'+s.cache_saves:'ERR';g('sk').textContent=s.cache_ts_str||'--';
    g('blv').textContent=s.bl;g('bs').value=s.bl_target;
    for(let i=0;i<4;i++)g('bp'+i).className=(i===s.bl_preset)?'on':'';
    g('ch').innerHTML=s.hist.map(v=>`<b style="height:${Math.max(2,v)}%;background:${v>=80?'#ef5350':v>=50?'#fbbf24':'#38bdf8'}"></b>`).join('');
  }catch(e){}
}
getCfg();poll();setInterval(poll,2000);
</script></body></html>
)html";

// ========================= Parallel 8080 Display Driver =========================
static const uint32_t M_CS = (1UL << PIN_LCD_CS);
static const uint32_t M_DC = (1UL << PIN_LCD_DC);
static const uint32_t M_WR = (1UL << PIN_LCD_WR);
static const uint32_t M_DATA1 =
  (1UL << (PIN_D0 - 32)) | (1UL << (PIN_D1 - 32)) | (1UL << (PIN_D2 - 32)) | (1UL << (PIN_D3 - 32)) |
  (1UL << (PIN_D4 - 32)) | (1UL << (PIN_D5 - 32)) | (1UL << (PIN_D6 - 32)) | (1UL << (PIN_D7 - 32));
static uint32_t dataLut[256];

static void buildDataLut() {
  const uint8_t pins[8] = {
    PIN_D0 - 32, PIN_D1 - 32, PIN_D2 - 32, PIN_D3 - 32,
    PIN_D4 - 32, PIN_D5 - 32, PIN_D6 - 32, PIN_D7 - 32
  };
  for (int v = 0; v < 256; v++) {
    uint32_t m = 0;
    for (int b = 0; b < 8; b++) if (v & (1 << b)) m |= (1UL << pins[b]);
    dataLut[v] = m;
  }
}

inline void csLo() { REG_WRITE(GPIO_OUT_W1TC_REG, M_CS); }
inline void csHi() { REG_WRITE(GPIO_OUT_W1TS_REG, M_CS); }
inline void dcLo() { REG_WRITE(GPIO_OUT_W1TC_REG, M_DC); }
inline void dcHi() { REG_WRITE(GPIO_OUT_W1TS_REG, M_DC); }
inline void wrPulse() {
  REG_WRITE(GPIO_OUT_W1TC_REG, M_WR);
  __asm__ __volatile__("nop; nop; nop; nop;");
  REG_WRITE(GPIO_OUT_W1TS_REG, M_WR);
}
inline void wr8(uint8_t b) {
  REG_WRITE(GPIO_OUT1_W1TC_REG, M_DATA1);
  REG_WRITE(GPIO_OUT1_W1TS_REG, dataLut[b]);
  wrPulse();
}
inline void wr16(uint16_t c) { wr8(c >> 8); wr8(c & 0xFF); }

void lcdCmd(uint8_t c)      { dcLo(); csLo(); wr8(c); csHi(); }
void lcdData(uint8_t d)     { dcHi(); csLo(); wr8(d); csHi(); }
void lcdData16(uint16_t d)  { dcHi(); csLo(); wr16(d); csHi(); }

void lcdWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  lcdCmd(0x2A); lcdData16(x0 + SCR_OX); lcdData16(x1 + SCR_OX);
  lcdCmd(0x2B); lcdData16(y0 + SCR_OY); lcdData16(y1 + SCR_OY);
  lcdCmd(0x2C);
}

void lcdInit() {
  buildDataLut();
  pinMode(PIN_LCD_PW, OUTPUT); digitalWrite(PIN_LCD_PW, HIGH); delay(10);
  pinMode(PIN_BL, OUTPUT); analogWrite(PIN_BL, blLevel);
  const gpio_num_t outPins[] = {
    PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_WR, PIN_LCD_RD, PIN_LCD_RS,
    PIN_D0, PIN_D1, PIN_D2, PIN_D3, PIN_D4, PIN_D5, PIN_D6, PIN_D7
  };
  for (gpio_num_t p : outPins) pinMode(p, OUTPUT);
  digitalWrite(PIN_LCD_CS, HIGH); digitalWrite(PIN_LCD_WR, HIGH); digitalWrite(PIN_LCD_RD, HIGH);

  digitalWrite(PIN_LCD_RS, HIGH); delay(10);
  digitalWrite(PIN_LCD_RS, LOW);  delay(10);
  digitalWrite(PIN_LCD_RS, HIGH); delay(120);

  // Keep your existing ST7789V init register sequence here (orientation 0x36=0x60, 0x3A=0x05,
  // power/gamma commands, inversion 0x21, sleep out 0x11 + delay(120), display on 0x29 + delay(80)).
}

void fillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t col) {
  if (x >= SCR_W || y >= SCR_H || !w || !h) return;
  if (x + w > SCR_W) w = SCR_W - x;
  if (y + h > SCR_H) h = SCR_H - y;
  lcdWindow(x, y, x + w - 1, y + h - 1);
  dcHi(); csLo();
  uint32_t total = (uint32_t)w * h;
  uint8_t hi = col >> 8, lo = col & 0xFF;
  if (hi == lo) {
    REG_WRITE(GPIO_OUT1_W1TC_REG, M_DATA1);
    REG_WRITE(GPIO_OUT1_W1TS_REG, dataLut[hi]);
    for (uint32_t i = 0; i < total * 2UL; i++) wrPulse();
  } else {
    for (uint32_t i = 0; i < total; i++) { wr8(hi); wr8(lo); }
  }
  csHi();
}
inline void fillScreen(uint16_t col) { fillRect(0, 0, SCR_W, SCR_H, col); }

// ========================= Text & Graphics Helpers =========================
uint32_t decodeUtf8(const char** pp) {
  const uint8_t* s = reinterpret_cast<const uint8_t*>(*pp);
  if (!*s) return 0;
  if (*s < 0x80) { (*pp)++; return *s; }
  if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
    uint32_t cp = ((*s & 0x1FU) << 6) | (s[1] & 0x3FU); *pp += 2; return cp;
  }
  if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    uint32_t cp = ((*s & 0x0FU) << 12) | ((s[1] & 0x3FU) << 6) | (s[2] & 0x3FU); *pp += 3; return cp;
  }
  if ((*s & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    uint32_t cp = ((*s & 0x07U) << 18) | ((s[1] & 0x3FU) << 12) | ((s[2] & 0x3FU) << 6) | (s[3] & 0x3FU); *pp += 4; return cp;
  }
  (*pp)++; return '?';
}

#if HAS_CJK_FONT
const CjkGlyph12* lookupCjk(uint32_t cp) {
  int lo = 0, hi = (int)cjkGlyphCount12 - 1;
  while (lo <= hi) {
    int mid = lo + ((hi - lo) >> 1);
    uint32_t v = cjkGlyphs12[mid].codepoint;
    if (v == cp) return &cjkGlyphs12[mid];
    if (v < cp) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}
#endif

void drawAsciiChar(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg) {
  if (c < 0x20 || c > 0x7E) c = '?';
  if (x + 6 > SCR_W || y + 7 > SCR_H) return;
  const uint8_t* g = font5x7[c - 0x20];
  lcdWindow(x, y, x + 5, y + 6);
  dcHi(); csLo();
  for (uint8_t r = 0; r < 7; r++) {
    for (uint8_t col = 0; col < 5; col++) wr16((g[r] & (1 << (4 - col))) ? fg : bg);
    wr16(bg);
  }
  csHi();
}

void drawAscii(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg) {
  for (; *s && x + 6 <= SCR_W; x += 6, s++) drawAsciiChar(x, y, *s, fg, bg);
}

void drawAsciiRight(uint16_t xR, uint16_t y, const char* s, uint8_t chars, uint16_t fg, uint16_t bg) {
  uint16_t fw = chars * 6;
  uint16_t x = (xR > fw) ? (xR - fw) : 0;
  uint8_t n = min((size_t)chars, strlen(s));
  for (uint8_t i = 0; i < chars - n; i++, x += 6) drawAsciiChar(x, y, ' ', fg, bg);
  for (uint8_t i = 0; i < n; i++, x += 6)         drawAsciiChar(x, y, s[i], fg, bg);
}

uint16_t textWidth(const char* s) {
  uint16_t w = 0;
  while (uint32_t cp = decodeUtf8(&s)) w += (cp < 0x80) ? 6 : 13;
  return w;
}

uint8_t drawGlyph12(uint16_t x, uint16_t y, uint32_t cp, uint16_t fg, uint16_t bg) {
  if (cp < 0x80) {
    if (x + 6 > SCR_W || y + 12 > SCR_H) return 6;
    char ch = (cp >= 0x20 && cp <= 0x7E) ? (char)cp : '?';
    const uint8_t* g = font5x7[ch - 0x20];
    lcdWindow(x, y, x + 5, y + 11);
    dcHi(); csLo();
    for (uint8_t r = 0; r < 12; r++) {
      if (r < 2 || r >= 9) { for (uint8_t k = 0; k < 6; k++) wr16(bg); }
      else {
        for (uint8_t k = 0; k < 5; k++) wr16((g[r - 2] & (1 << (4 - k))) ? fg : bg);
        wr16(bg);
      }
    }
    csHi();
    return 6;
  }
  if (x + 13 > SCR_W || y + 12 > SCR_H) return 13;
  #if HAS_CJK_FONT
    const CjkGlyph12* g = lookupCjk(cp);
  #endif
  lcdWindow(x, y, x + 12, y + 11);
  dcHi(); csLo();
  for (uint8_t r = 0; r < 12; r++) {
    uint16_t bits =
      #if HAS_CJK_FONT
        g ? g->rows[r] :
      #endif
        ((r == 1 || r == 10) ? 0x7FE0 : ((r > 1 && r < 10) ? 0x4020 : 0));
    for (uint8_t k = 0; k < 12; k++) wr16((bits & (1U << (15 - k))) ? fg : bg);
    wr16(bg);
  }
  csHi();
  return 13;
}

void drawText(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg) {
  while (uint32_t cp = decodeUtf8(&s)) {
    uint8_t gw = (cp < 0x80) ? 6 : 13;
    if (x + gw > SCR_W) break;
    x += drawGlyph12(x, y, cp, fg, bg);
  }
}

void drawTextW(uint16_t x, uint16_t y, const char* s, uint16_t maxW, uint16_t fg, uint16_t bg) {
  uint16_t limit = min((int)(x + maxW), (int)SCR_W);
  while (uint32_t cp = decodeUtf8(&s)) {
    uint8_t gw = (cp < 0x80) ? 6 : 13;
    if (x + gw > limit) break;
    x += drawGlyph12(x, y, cp, fg, bg);
  }
  if (x < limit) fillRect(x, y, limit - x, 12, bg);
}

void drawTextRightW(uint16_t xR, uint16_t y, const char* s, uint16_t maxW, uint16_t fg, uint16_t bg) {
  uint16_t fx = (xR > maxW) ? (xR - maxW) : 0;
  uint16_t tw = textWidth(s);
  if (tw > maxW) { drawTextW(fx, y, s, maxW, fg, bg); return; }
  if (maxW > tw) fillRect(fx, y, maxW - tw, 12, bg);
  drawText(fx + (maxW - tw), y, s, fg, bg);
}

void drawOutline(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t col) {
  fillRect(x, y, w, 1, col);
  fillRect(x, y + h - 1, w, 1, col);
  fillRect(x, y, 1, h, col);
  fillRect(x + w - 1, y, 1, h, col);
}

void drawPanel(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg, uint16_t bd, uint16_t acc = 0) {
  fillRect(x, y, w, h, bg);
  drawOutline(x, y, w, h, bd);
  if (acc && w > 2) fillRect(x + 1, y, w - 2, 2, acc);
}

void drawBar(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t pct, uint16_t trk, uint16_t fill) {
  if (pct > 100) pct = 100;
  uint16_t fw = (uint16_t)((uint32_t)w * pct / 100U);
  if (fw) fillRect(x, y, fw, h, fill);
  if (fw < w) fillRect(x + fw, y, w - fw, h, trk);
}

void drawSignal(uint16_t x, uint16_t y, int rssi, bool on) {
  int bars = !on ? 0 : (rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1);
  for (int i = 0; i < 4; i++) {
    uint16_t bh = 3 + i * 2;
    fillRect(x + i * 5, y + (9 - bh), 3, bh, i < bars ? C_GREEN : C_BORDER);
  }
}

uint16_t batColor(int pct)  { return pct < 20 ? C_RED : pct < 45 ? C_AMBER : C_GREEN; }
uint16_t cpuColor(float v)  { return v >= 80.0f ? C_RED : v >= 50.0f ? C_AMBER : C_CYAN; }

// ========================= Utility & JSON Helpers =========================
uint8_t targetBl() { return constrain(cfg.blPresets[cfg.blPresetIdx % 4], 15, 255); }

void fmtUptime(char* out, size_t n) {
  uint32_t s = millis() / 1000UL;
  snprintf(out, n, "%02lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)((s % 3600) / 60), (unsigned long)(s % 60));
}
void fmtHms(time_t t, char* out, size_t n) {
  if (t < EPOCH_FLOOR) { snprintf(out, n, "--:--:--"); return; }
  struct tm ti; localtime_r(&t, &ti);
  snprintf(out, n, "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
}
void fmtFullTime(time_t t, char* out, size_t n) {
  if (t < EPOCH_FLOOR) { snprintf(out, n, "--"); return; }
  struct tm ti; localtime_r(&t, &ti);
  snprintf(out, n, "%04d-%02d-%02d %02d:%02d:%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
}

void jsonEsc(const char* src, char* dst, size_t n) {
  size_t j = 0;
  for (size_t i = 0; src[i] && j + 2 < n; i++) {
    if (src[i] == '"' || src[i] == '\\') { dst[j++] = '\\'; dst[j++] = src[i]; }
    else if ((uint8_t)src[i] >= 0x20) dst[j++] = src[i];
  }
  dst[j] = '\0';
}

const char* jVal(const char* j, const char* k) {
  char pat[36]; snprintf(pat, sizeof(pat), "\"%s\":", k);
  const char* p = strstr(j, pat);
  if (!p) return nullptr;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  return p;
}
long  jLong(const char* j, const char* k, long d)   { const char* p = jVal(j, k); return p ? strtol(p, nullptr, 10) : d; }
float jFloat(const char* j, const char* k, float d) { const char* p = jVal(j, k); return p ? strtof(p, nullptr) : d; }
uint8_t jArr(const char* j, const char* k, uint8_t* out, uint8_t cap) {
  const char* p = jVal(j, k);
  if (!p || *p != '[') return 0;
  p++; uint8_t c = 0;
  while (*p && *p != ']' && c < cap) {
    while (*p == ' ' || *p == '\t' || *p == ',') p++;
    if (*p == ']' || !*p) break;
    char* end = nullptr; long v = strtol(p, &end, 10);
    if (end == p) break;
    out[c++] = (uint8_t)constrain(v, 0L, 255L); p = end;
  }
  return c;
}

void drawCurrentFooter();
void stopWeb();

void toast(const char* msg, uint16_t col = C_GREEN, uint32_t ms = 1600) {
  snprintf(toastMsg, sizeof(toastMsg), "%s", msg);
  toastCol = col; toastEndMs = millis() + ms; toastOn = true;
  if (!nightOff) drawCurrentFooter();
}

// ========================= Menu Metadata =========================
uint16_t menuCol(uint8_t i) {
  static const uint16_t cols[MENU_ITEM_COUNT] = { C_CYAN, C_PURPLE, C_GREEN, C_ORANGE, C_BLUE, C_TEAL, C_AMBER };
  return (i < MENU_ITEM_COUNT) ? cols[i] : C_AMBER;
}
const char* menuTitle(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_OVERVIEW: return s->mOvT;
    case MENU_SYSTEM:   return s->mSysT;
    case MENU_TRACKER:  return s->mTrkT;
    case MENU_BATTERY:  return s->mBatT;
    case MENU_WIFI:     return s->mWifiT;
    case MENU_REMOTE:   return s->mRemoteT;
    default:            return s->mLangT;
  }
}
const char* menuDesc(const LangStrings* s, uint8_t i) {
  switch (i) {
    case MENU_OVERVIEW: return s->mOvD;
    case MENU_SYSTEM:   return s->mSysD;
    case MENU_TRACKER:  return s->mTrkD;
    case MENU_BATTERY:  return s->mBatD;
    case MENU_WIFI:     return s->mWifiD;
    case MENU_REMOTE:   return s->mRemoteD;
    default:            return s->mLangD;
  }
}
ViewID menuTarget(uint8_t i) {
  switch (i) {
    case MENU_OVERVIEW: return VIEW_OVERVIEW;
    case MENU_SYSTEM:   return VIEW_SYSTEM;
    case MENU_TRACKER:  return VIEW_TRACKER;
    case MENU_BATTERY:  return VIEW_BATTERY;
    case MENU_WIFI:     return VIEW_WIFI;
    case MENU_REMOTE:   return VIEW_REMOTE;
    default:            return VIEW_MENU;
  }
}

// ========================= Chrome (Top Bar & Footer) =========================
void drawTopBar(const char* title, uint16_t acc, uint8_t pageIdx) {
  bool wOn = (WiFi.status() == WL_CONNECTED);
  if (fullRedraw) {
    fillRect(0, 0, SCR_W, 17, C_BG);
    fillRect(0, 17, SCR_W, 1, C_BORDER);
    fillRect(0, 3, 3, 11, acc);
    drawText(8, 3, title, C_TEXT, C_BG);
    drawOutline(236, 5, 16, 8, C_DIM);
    fillRect(252, 7, 2, 4, C_DIM);
    fillRect(289, 5, 1, 8, C_BORDER);

    char pb[8];
    if (currentView == VIEW_REMOTE) snprintf(pb, sizeof(pb), "%u/2", (unsigned)(remoteTab + 1));
    else                            snprintf(pb, sizeof(pb), "%u/%u", (unsigned)(pageIdx + 1), (unsigned)VIEW_CYCLE_COUNT);
    drawAsciiRight(314, 5, pb, 3, acc, C_BG);

    lastBarWifi = !wOn; lastBarBat = -1; lastBarSec = -2;
  }

  time_t nowT = time(nullptr);
  int secKey = -1;
  if (nowT >= EPOCH_FLOOR) {
    struct tm ti; localtime_r(&nowT, &ti);
    secKey = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
  }
  if (secKey != lastBarSec) {
    char tb[12]; fmtHms(nowT, tb, sizeof(tb));
    drawAscii(166, 5, tb, secKey >= 0 ? C_DIM : C_MUTE, C_BG);
    lastBarSec = secKey;
  }
  if (wOn != lastBarWifi) {
    fillRect(226, 6, 5, 5, wOn ? C_GREEN : C_RED);
    lastBarWifi = wOn;
  }
  if (batPct != lastBarBat) {
    uint16_t fw = (uint16_t)((uint32_t)12 * batPct / 100U);
    if (fw) fillRect(238, 7, fw, 4, batColor(batPct));
    if (fw < 12) fillRect(238 + fw, 7, 12 - fw, 4, C_TRACK);
    char bb[8]; snprintf(bb, sizeof(bb), "%d%%", batPct);
    drawAsciiRight(283, 5, bb, 4, C_DIM, C_BG);
    lastBarBat = batPct;
  }
}

void drawFooter(const char* leftTxt, const char* rightTxt, uint8_t idx, uint16_t acc) {
  fillRect(0, 154, SCR_W, 1, C_BORDER);
  fillRect(0, 155, SCR_W, 15, C_BG);
  drawText(8, 157, leftTxt, C_MUTE, C_BG);

  if (currentView == VIEW_REMOTE) {
    uint16_t dx = 152;
    for (uint8_t i = 0; i < 2; i++) {
      if (i == remoteTab) { fillRect(dx, 161, 8, 3, acc); dx += 11; }
      else                { fillRect(dx, 161, 3, 3, C_BORDER); dx += 6; }
    }
  } else {
    uint16_t dx = 141;
    for (uint8_t i = 0; i < VIEW_CYCLE_COUNT; i++) {
      if (i == idx) { fillRect(dx, 161, 8, 3, acc); dx += 11; }
      else          { fillRect(dx, 161, 3, 3, C_BORDER); dx += 6; }
    }
  }

  if (toastOn && (int32_t)(millis() - toastEndMs) < 0)
    drawTextRightW(312, 157, toastMsg, 120, toastCol, C_BG);
  else
    drawTextRightW(312, 157, rightTxt, 120, C_MUTE, C_BG);
}

void drawCurrentFooter() {
  const LangStrings* s = &STR[currentLang];
  switch (currentView) {
    case VIEW_MENU:     drawFooter(s->fMenuL,     s->fMenuR,   VIEW_MENU,     C_BLUE);   break;
    case VIEW_OVERVIEW: drawFooter(s->fOverviewL, s->fOvR,     VIEW_OVERVIEW, C_CYAN);   break;
    case VIEW_SYSTEM:   drawFooter(s->fNavL,      s->fSysR,    VIEW_SYSTEM,   C_PURPLE); break;
    case VIEW_TRACKER:  drawFooter(s->fNavL,      s->fTrkR,    VIEW_TRACKER,  C_GREEN);  break;
    case VIEW_BATTERY:  drawFooter(s->fNavL,      s->fBatR,    VIEW_BATTERY,  C_ORANGE); break;
    case VIEW_WIFI:     drawFooter(s->fNavL,      s->fWifiR,   VIEW_WIFI,     C_BLUE);   break;
    case VIEW_REMOTE:   drawFooter(s->fRemoteL,   s->fRemoteR, remoteTab,     C_TEAL);   break;
    default: break;
  }
}

// ========================= Scrollable Menu (7 items / 6 visible) =========================
void syncMenuScroll() {
  if (menuSel < menuTop) menuTop = menuSel;
  else if (menuSel >= menuTop + MENU_VISIBLE) menuTop = menuSel - MENU_VISIBLE + 1;
}

void drawScrollbar() {
  if (MENU_ITEM_COUNT <= MENU_VISIBLE) return;
  constexpr uint16_t tx = 315, ty = 22, tw = 2, th = 124;
  fillRect(tx, ty, tw, th, C_TRACK);
  uint16_t sh = max((uint16_t)16, (uint16_t)((uint32_t)th * MENU_VISIBLE / MENU_ITEM_COUNT));
  uint16_t sy = ty + (uint16_t)((uint32_t)(th - sh) * menuTop / (MENU_ITEM_COUNT - MENU_VISIBLE));
  fillRect(tx, sy, tw, sh, C_BLUE);
}

void drawMenuRow(uint8_t idx, uint8_t slot) {
  const LangStrings* s = &STR[currentLang];
  uint16_t y = 22 + slot * 21;
  bool sel = (idx == menuSel);
  uint16_t bg = sel ? C_PANEL_HI : C_BG;
  fillRect(8, y, 304, 19, bg);
  if (sel) {
    drawOutline(8, y, 304, 19, C_BORDER);
    fillRect(8, y, 3, 19, menuCol(idx));
  }
  char num[4]; snprintf(num, sizeof(num), "%02u", (unsigned)(idx + 1));
  drawAscii(15, y + 5, num, sel ? menuCol(idx) : C_MUTE, bg);
  drawText(33, y + 3, menuTitle(s, idx), sel ? C_TEXT : C_DIM, bg);
  if (idx == MENU_LANG) {
    #if HAS_CJK_FONT
      drawText(92, y + 3, s->mLangD, sel ? C_DIM : C_MUTE, bg);
      drawTextRightW(292, y + 3, s->langBadge, 36, sel ? C_AMBER : C_DIM, bg);
    #else
      drawAscii(92, y + 5, "Add cjk_font12.h for ZH-TW", sel ? C_AMBER : C_MUTE, bg);
      drawAscii(276, y + 5, "EN", sel ? C_AMBER : C_DIM, bg);
    #endif
  } else {
    drawText(92, y + 3, menuDesc(s, idx), sel ? C_DIM : C_MUTE, bg);
  }
  if (sel) drawAscii(298, y + 5, ">", menuCol(idx), bg);
}

void viewMenu() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tMenu, C_BLUE, VIEW_MENU);
    for (uint8_t sl = 0; sl < MENU_VISIBLE; sl++)
      if (menuTop + sl < MENU_ITEM_COUNT) drawMenuRow(menuTop + sl, sl);
    drawScrollbar();
    drawCurrentFooter();
    prevMenuSel = menuSel; prevMenuTop = menuTop; fullRedraw = false;
    return;
  }
  drawTopBar(s->tMenu, C_BLUE, VIEW_MENU);
  if (prevMenuTop != menuTop) {
    for (uint8_t sl = 0; sl < MENU_VISIBLE; sl++)
      if (menuTop + sl < MENU_ITEM_COUNT) drawMenuRow(menuTop + sl, sl);
    drawScrollbar();
    prevMenuTop = menuTop; prevMenuSel = menuSel;
  } else if (prevMenuSel != menuSel) {
    if (prevMenuSel >= menuTop && prevMenuSel < menuTop + MENU_VISIBLE) drawMenuRow(prevMenuSel, prevMenuSel - menuTop);
    if (menuSel >= menuTop && menuSel < menuTop + MENU_VISIBLE)         drawMenuRow(menuSel, menuSel - menuTop);
    prevMenuSel = menuSel;
  }
}

// ========================= Page Renderers =========================
void viewOverview() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tOverview, C_CYAN, VIEW_OVERVIEW);
    drawPanel(8, 22, 149, 34, C_PANEL, C_BORDER);
    drawPanel(163, 22, 149, 34, C_PANEL, C_BORDER);
    drawPanel(8, 60, 149, 34, C_PANEL, C_BORDER);
    drawPanel(163, 60, 149, 34, C_PANEL, C_BORDER);
    drawText(14, 26, "CPU", C_CYAN, C_PANEL);
    drawText(169, 26, s->lblTemp, C_AMBER, C_PANEL);
    drawText(14, 64, s->lblHeap, C_PURPLE, C_PANEL);
    drawText(169, 64, s->lblBat, C_GREEN, C_PANEL);
    drawPanel(8, 99, 304, 50, C_PANEL, C_BORDER);
    drawText(14, 103, s->lblCpuTrace, C_DIM, C_PANEL);
    fillRect(14, 143, 292, 1, C_BORDER);
    drawCurrentFooter();
    fullRedraw = false;
  } else {
    drawTopBar(s->tOverview, C_CYAN, VIEW_OVERVIEW);
  }
  char b[64], up[16];
  uint8_t cp = (uint8_t)constrain(cpuLoad, 0.0f, 100.0f);
  snprintf(b, sizeof(b), "%u%%", (unsigned)cp);
  drawAsciiRight(151, 28, b, 5, C_TEXT, C_PANEL);
  drawBar(14, 44, 137, 5, cp, C_TRACK, cpuColor(cpuLoad));

  snprintf(b, sizeof(b), "%.1fC", tempC);
  drawAsciiRight(306, 28, b, 6, C_TEXT, C_PANEL);
  drawBar(169, 44, 137, 5, (uint8_t)constrain((tempC - 10.0f) / 70.0f * 100.0f, 0.0f, 100.0f), C_TRACK, C_AMBER);

  uint8_t hp = heapTotal ? (uint8_t)((1.0f - (float)heapFree / heapTotal) * 100.0f) : 0;
  snprintf(b, sizeof(b), "%lu/%luK", (unsigned long)(heapFree / 1024), (unsigned long)(heapTotal / 1024));
  drawAsciiRight(151, 66, b, 10, C_TEXT, C_PANEL);
  drawBar(14, 82, 137, 5, hp, C_TRACK, C_PURPLE);

  snprintf(b, sizeof(b), "%.2fV %d%%", batV, batPct);
  drawAsciiRight(306, 66, b, 10, C_TEXT, C_PANEL);
  drawBar(169, 82, 137, 5, (uint8_t)batPct, C_TRACK, batColor(batPct));

  fmtUptime(up, sizeof(up));
  snprintf(b, sizeof(b), s->ovTraceRightFmt, up, (unsigned)((uint32_t)blLevel * 100U / 255U));
  drawTextRightW(306, 103, b, 180, C_DIM, C_PANEL);

  for (uint8_t i = 0; i < HIST_LEN; i++) {
    uint16_t bx = 14 + i * 6;
    uint8_t v = 0;
    if (i < histCount) {
      int k = (int)histIdx - histCount + i;
      while (k < 0) k += HIST_LEN;
      v = cpuHist[k % HIST_LEN];
    }
    uint16_t bh = v ? min((uint16_t)24, (uint16_t)((uint32_t)v * 24U / 100U)) : 0;
    if (!bh && i < histCount) bh = 1;
    if (bh < 24) fillRect(bx, 118, 4, 24 - bh, C_PANEL);
    if (bh) fillRect(bx, 118 + (24 - bh), 4, bh, i < histCount ? cpuColor(v) : C_BORDER);
  }
}

void viewSystem() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tSystem, C_PURPLE, VIEW_SYSTEM);
    drawPanel(8, 23, 304, 125, C_PANEL, C_BORDER);
    drawText(16, 30, "CPU", C_CYAN, C_PANEL);
    drawText(16, 52, s->lblTemp, C_AMBER, C_PANEL);
    drawText(16, 74, s->lblHeap, C_PURPLE, C_PANEL);
    drawText(16, 96, "PSRAM", C_ORANGE, C_PANEL);
    fillRect(16, 118, 288, 1, C_BORDER);
    drawCurrentFooter();
    fullRedraw = false;
  } else {
    drawTopBar(s->tSystem, C_PURPLE, VIEW_SYSTEM);
  }
  char b[96], up[16];
  drawBar(66, 33, 146, 6, (uint8_t)constrain(cpuLoad, 0.0f, 100.0f), C_TRACK, cpuColor(cpuLoad));
  snprintf(b, sizeof(b), "%.1f%%", cpuLoad); drawAsciiRight(304, 32, b, 7, C_TEXT, C_PANEL);

  drawBar(66, 55, 146, 6, (uint8_t)constrain((tempC - 10.0f) / 70.0f * 100.0f, 0.0f, 100.0f), C_TRACK, C_AMBER);
  snprintf(b, sizeof(b), "%.1f C", tempC); drawAsciiRight(304, 54, b, 7, C_TEXT, C_PANEL);

  drawBar(66, 77, 146, 6, heapTotal ? (uint8_t)((1.0f - (float)heapFree / heapTotal) * 100.0f) : 0, C_TRACK, C_PURPLE);
  snprintf(b, sizeof(b), "%lu/%luK", (unsigned long)(heapFree / 1024), (unsigned long)(heapTotal / 1024));
  drawAsciiRight(304, 76, b, 11, C_TEXT, C_PANEL);

  drawBar(66, 99, 146, 6, psramTotal ? (uint8_t)((1.0f - (float)psramFree / psramTotal) * 100.0f) : 0, C_TRACK, C_ORANGE);
  if (psramTotal) snprintf(b, sizeof(b), "%lu/%luK", (unsigned long)(psramFree / 1024), (unsigned long)(psramTotal / 1024));
  else            snprintf(b, sizeof(b), "N/A");
  drawAsciiRight(304, 98, b, 11, C_TEXT, C_PANEL);

  fmtUptime(up, sizeof(up));
  snprintf(b, sizeof(b), s->sysSummaryFmt, up, batV, batPct, blLevel);
  drawTextW(16, 126, b, 288, C_DIM, C_PANEL);
}

void viewTracker() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tTracker, C_GREEN, VIEW_TRACKER);
    drawPanel(8, 23, 149, 58, C_PANEL, C_BORDER);
    drawPanel(163, 23, 149, 58, C_PANEL, C_BORDER);
    drawPanel(8, 86, 304, 62, C_PANEL, C_BORDER);
    drawText(16, 28, s->trkLinkT, C_MUTE, C_PANEL);
    drawText(171, 28, s->trkCacheT, C_MUTE, C_PANEL);
    drawText(16, 90, s->trkInputT, C_MUTE, C_PANEL);
    fillRect(16, 104, 288, 1, C_BORDER);
    drawCurrentFooter();
    fullRedraw = false;
  } else {
    drawTopBar(s->tTracker, C_GREEN, VIEW_TRACKER);
  }
  char b[64];
  bool on = (WiFi.status() == WL_CONNECTED);
  fillRect(16, 48, 6, 6, on ? C_GREEN : C_RED);
  drawTextW(26, 45, on ? s->online : s->offline, 118, on ? C_GREEN : C_RED, C_PANEL);
  if (on) snprintf(b, sizeof(b), s->trkRssiFmt, WiFi.RSSI());
  else    snprintf(b, sizeof(b), "%s", s->offlineFb);
  drawTextW(16, 63, b, 134, C_DIM, C_PANEL);

  uint16_t cc = !fsOk ? C_RED : (cacheSaved || cacheLoaded ? C_GREEN : C_AMBER);
  const char* ct = !fsOk ? s->cacheErr : (cacheSaved ? s->cacheSaved : (cacheLoaded ? s->cacheLoaded : s->cacheEmpty));
  fillRect(171, 48, 6, 6, cc);
  drawTextW(181, 45, ct, 118, cc, C_PANEL);
  if (saveEpoch >= EPOCH_FLOOR) {
    char tb[12]; fmtHms(saveEpoch, tb, sizeof(tb));
    snprintf(b, sizeof(b), "%s #%lu", tb, (unsigned long)saveCount);
  } else if (cacheSaved) {
    snprintf(b, sizeof(b), s->trkSavedFmt, (unsigned long)((millis() - lastSaveMs) / 1000UL), (unsigned long)saveCount);
  } else {
    snprintf(b, sizeof(b), "%s", cacheLoaded ? s->trkRestored : s->trkAwait);
  }
  drawTextW(171, 63, b, 134, C_DIM, C_PANEL);

  bool aLow = (digitalRead(PIN_BTN_A) == LOW), bLow = (digitalRead(PIN_BTN_B) == LOW);
  fillRect(16, 109, 138, 18, aLow ? C_PANEL_HI : C_BG);
  drawOutline(16, 109, 138, 18, aLow ? C_CYAN : C_BORDER);
  fillRect(22, 116, 5, 5, aLow ? C_CYAN : C_MUTE);
  drawTextW(32, 112, aLow ? s->btnALo : s->btnAHi, 118, aLow ? C_TEXT : C_DIM, aLow ? C_PANEL_HI : C_BG);

  fillRect(166, 109, 138, 18, bLow ? C_PANEL_HI : C_BG);
  drawOutline(166, 109, 138, 18, bLow ? C_GREEN : C_BORDER);
  fillRect(172, 116, 5, 5, bLow ? C_GREEN : C_MUTE);
  drawTextW(182, 112, bLow ? s->btnBLo : s->btnBHi, 118, bLow ? C_TEXT : C_DIM, bLow ? C_PANEL_HI : C_BG);

  const char* mode = nightOff ? s->modeNight : (blLevel < targetBl() ? s->modeDim : s->modeActive);
  snprintf(b, sizeof(b), s->trkBlFmt, blLevel, (unsigned)(cfg.blPresetIdx + 1), mode);
  drawTextW(16, 131, b, 288, C_DIM, C_PANEL);
}

void viewBattery() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tBattery, C_ORANGE, VIEW_BATTERY);
    drawPanel(8, 23, 304, 125, C_PANEL, C_BORDER);
    drawOutline(20, 38, 76, 36, C_DIM);
    fillRect(96, 49, 4, 14, C_DIM);
    drawText(20, 84, s->batPin, C_MUTE, C_PANEL);
    drawAscii(20, 101, "ADC1_CH0", C_MUTE, C_PANEL);
    char d[32]; snprintf(d, sizeof(d), s->batDivFmt, BAT_DIVIDER);
    drawText(20, 114, d, C_MUTE, C_PANEL);
    fillRect(114, 32, 1, 108, C_BORDER);
    drawText(126, 32, s->batVolt, C_DIM, C_PANEL);
    drawText(126, 50, s->batCharge, C_DIM, C_PANEL);
    drawText(126, 78, s->batRange, C_DIM, C_PANEL);
    drawText(126, 97, s->batState, C_DIM, C_PANEL);
    drawText(126, 116, s->batRaw, C_DIM, C_PANEL);
    char rng[24]; snprintf(rng, sizeof(rng), "%.2f-%.2fV", BAT_V_MIN, BAT_V_MAX);
    drawAsciiRight(300, 80, rng, 12, C_DIM, C_PANEL);
    drawCurrentFooter();
    fullRedraw = false;
  } else {
    drawTopBar(s->tBattery, C_ORANGE, VIEW_BATTERY);
  }
  uint16_t bc = batColor(batPct);
  uint8_t segs = min((uint8_t)5, (uint8_t)((batPct + 10) / 20));
  if (batPct > 0 && !segs) segs = 1;
  for (uint8_t i = 0; i < 5; i++) fillRect(24 + i * 14, 42, 12, 28, i < segs ? bc : C_TRACK);
  char b[32];
  snprintf(b, sizeof(b), "%.2f V", batV); drawAsciiRight(300, 34, b, 9, C_TEXT, C_PANEL);
  snprintf(b, sizeof(b), "%d%%", batPct); drawAsciiRight(300, 52, b, 5, bc, C_PANEL);
  drawBar(126, 66, 174, 5, (uint8_t)batPct, C_TRACK, bc);
  const char* st = batV > 4.25f ? s->batHigh : (batPct >= 45 ? s->batGood : (batPct >= 20 ? s->batLow : s->batCrit));
  drawTextRightW(300, 97, st, 80, batV > 4.25f ? C_CYAN : bc, C_PANEL);
  snprintf(b, sizeof(b), "%u / 4095", batRaw); drawAsciiRight(300, 118, b, 12, C_DIM, C_PANEL);
}

void viewWifi() {
  const LangStrings* s = &STR[currentLang];
  if (fullRedraw) {
    fillScreen(C_BG);
    drawTopBar(s->tWifi, C_BLUE, VIEW_WIFI);
    drawPanel(8, 23, 304, 125, C_PANEL, C_BORDER);
    drawText(16, 29, s->wStat, C_MUTE, C_PANEL);
    drawText(16, 51, s->wSsid, C_MUTE, C_PANEL);
    drawText(16, 73, s->wIp, C_MUTE, C_PANEL);
    drawText(16, 95, s->wRssi, C_MUTE, C_PANEL);
    drawText(16, 118, s->wWeb, C_MUTE, C_PANEL);
    for (uint16_t y : {46, 68, 90, 112}) fillRect(16, y, 288, 1, C_BORDER);
    drawCurrentFooter();
    fullRedraw = false;
  } else {
    drawTopBar(s->tWifi, C_BLUE, VIEW_WIFI);
  }
  bool on = (WiFi.status() == WL_CONNECTED);
  int rssi = on ? WiFi.RSSI() : 0;
  fillRect(82, 33, 5, 5, on ? C_GREEN : C_RED);
  drawTextW(92, 29, on ? s->wConn : s->wDisc, 140, on ? C_GREEN : C_RED, C_PANEL);
  drawTextW(82, 51, on ? WiFi.SSID().c_str() : "-", 218, C_TEXT, C_PANEL);
  drawTextW(82, 73, on ? WiFi.localIP().toString().c_str() : "0.0.0.0", 140, C_TEXT, C_PANEL);
  char rb[48];
  if (on) snprintf(rb, sizeof(rb), "%d dBm (%s)", rssi, rssi >= -60 ? s->sigGood : (rssi >= -75 ? s->sigFair : s->sigWeak));
  else    snprintf(rb, sizeof(rb), "--");
  drawTextW(82, 95, rb, 190, on ? C_DIM : C_MUTE, C_PANEL);
  drawSignal(280, 96, rssi, on);
  if (on && webUp) {
    char ub[40]; snprintf(ub, sizeof(ub), "http://%s", WiFi.localIP().toString().c_str());
    drawTextW(82, 118, ub, 220, C_CYAN, C_PANEL);
  } else {
    drawTextW(82, 118, s->wPortalHint, 220, C_DIM, C_PANEL);
  }
}

void viewRemote() {
  const LangStrings* s = &STR[currentLang];
  if (!fullRedraw) { drawTopBar(s->tRemote, C_TEAL, VIEW_REMOTE); return; }

  fillScreen(C_BG);
  drawTopBar(s->tRemote, C_TEAL, VIEW_REMOTE);
  drawPanel(8, 23, 304, 125, C_PANEL, C_BORDER);
  bool ready = (WiFi.status() == WL_CONNECTED) && webUp;

  if (remoteTab == 0) {
    drawText(16, 29, s->rmtTab1T, C_TEAL, C_PANEL);
    const char* st = ready ? s->rmtLinkOn : s->rmtLinkOff;
    uint16_t sc = ready ? C_GREEN : C_AMBER;
    uint16_t tw = min((uint16_t)125, textWidth(st));
    fillRect(304 - tw - 10, 33, 5, 5, sc);
    drawTextRightW(304, 29, st, 125, sc, C_PANEL);
    fillRect(16, 44, 288, 1, C_BORDER);

    drawPanel(16, 49, 288, 22, C_PANEL_HI, C_BORDER, ready ? C_TEAL : C_AMBER);
    char lb[24], vb[48];
    if (ready) {
      snprintf(lb, sizeof(lb), "%s:", s->rmtUrlLbl);
      snprintf(vb, sizeof(vb), "http://%s", WiFi.localIP().toString().c_str());
      drawText(22, 54, lb, C_DIM, C_PANEL_HI);
      drawTextW(58, 54, vb, 240, C_CYAN, C_PANEL_HI);
    } else {
      snprintf(lb, sizeof(lb), "%s:", s->rmtApLbl);
      snprintf(vb, sizeof(vb), "T-Display-S3-Setup / 192.168.4.1");
      drawText(22, 54, lb, C_DIM, C_PANEL_HI);
      drawTextW(58, 54, vb, 240, C_AMBER, C_PANEL_HI);
    }

    char line[72];
    if (ready) {
      snprintf(line, sizeof(line), s->rmtOn1, WiFi.SSID().c_str()); drawTextW(16, 76, line, 288, C_TEXT, C_PANEL);
      snprintf(line, sizeof(line), s->rmtOn2, WiFi.localIP().toString().c_str()); drawTextW(16, 94, line, 288, C_TEXT, C_PANEL);
      drawTextW(16, 112, s->rmtOn3, 288, C_DIM, C_PANEL);
    } else {
      drawTextW(16, 76, s->rmtOff1, 288, C_TEXT, C_PANEL);
      drawTextW(16, 94, s->rmtOff2, 288, C_TEXT, C_PANEL);
      drawTextW(16, 112, s->rmtOff3, 288, C_DIM, C_PANEL);
    }
    fillRect(16, 128, 288, 1, C_BORDER);
    drawTextW(16, 132, s->rmtNote, 288, C_TEAL, C_PANEL);
  } else {
    drawText(16, 29, s->rmtTab2T, C_TEAL, C_PANEL);
    drawTextRightW(304, 29, s->rmtTab2Badge, 80, C_AMBER, C_PANEL);
    fillRect(16, 44, 288, 1, C_BORDER);
    drawTextW(16, 49, s->rmtUse1, 288, C_TEXT, C_PANEL);
    drawTextW(16, 65, s->rmtUse2, 288, C_TEXT, C_PANEL);
    drawTextW(16, 81, s->rmtUse3, 288, C_TEXT, C_PANEL);
    drawTextW(16, 97, s->rmtUse4, 288, C_TEXT, C_PANEL);
    fillRect(16, 113, 288, 1, C_BORDER);
    drawTextW(16, 117, s->rmtUse5, 288, C_CYAN, C_PANEL);
    drawTextW(16, 132, s->rmtUse6, 288, C_DIM, C_PANEL);
  }
  drawCurrentFooter();
  fullRedraw = false;
}

void drawOverlay(const char* title, const char* l1, const char* l2, uint16_t acc) {
  fillScreen(C_BG);
  drawPanel(24, 40, 272, 90, C_PANEL, C_BORDER, acc);
  drawText(38, 52, title, acc, C_PANEL);
  fillRect(38, 69, 244, 1, C_BORDER);
  drawTextW(38, 78, l1, 244, C_TEXT, C_PANEL);
  drawTextW(38, 98, l2, 244, C_DIM, C_PANEL);
}

void renderCurrent() {
  if (nightOff) return;
  switch (currentView) {
    case VIEW_MENU:     viewMenu(); break;
    case VIEW_OVERVIEW: viewOverview(); break;
    case VIEW_SYSTEM:   viewSystem(); break;
    case VIEW_TRACKER:  viewTracker(); break;
    case VIEW_BATTERY:  viewBattery(); break;
    case VIEW_WIFI:     viewWifi(); break;
    case VIEW_REMOTE:   viewRemote(); break;
    default: break;
  }
}

// ========================= Sensors, Storage & NTP =========================
void readBattery() {
  uint32_t sum = 0;
  for (int i = 0; i < 4; i++) sum += analogRead(PIN_BAT_ADC);
  batRaw = (uint16_t)(sum / 4U);
  batV = (batRaw / 4095.0f) * 3.3f * BAT_DIVIDER;
  batPct = (int)constrain((batV - BAT_V_MIN) / (BAT_V_MAX - BAT_V_MIN) * 100.0f, 0.0f, 100.0f);
}

void saveConfig() {
  if (!fsOk) return;
  File f = LittleFS.open("/config.json", "w");
  if (!f) return;
  char b[360];
  int n = snprintf(b, sizeof(b),
    "{\"lang\":%u,\"bl_idx\":%u,\"presets\":[%u,%u,%u,%u],\"dim\":%u,\"dim_sec\":%u,\"sleep_sec\":%u,\"sleep_mode\":%u,\"tz_min\":%d,\"cache_sec\":%u}",
    (unsigned)currentLang, (unsigned)(cfg.blPresetIdx % 4),
    (unsigned)cfg.blPresets[0], (unsigned)cfg.blPresets[1], (unsigned)cfg.blPresets[2], (unsigned)cfg.blPresets[3],
    (unsigned)cfg.blDim, (unsigned)cfg.dimSec, (unsigned)cfg.sleepSec, (unsigned)cfg.sleepMode, (int)cfg.tzMin, (unsigned)cfg.cacheSec);
  if (n > 0) f.write((const uint8_t*)b, min(n, (int)sizeof(b) - 1));
  f.close();
}

void loadConfig() {
  if (!fsOk || !LittleFS.exists("/config.json")) {
    #if !HAS_CJK_FONT
      currentLang = LANG_EN;
    #endif
    return;
  }
  File f = LittleFS.open("/config.json", "r");
  if (!f) return;
  size_t sz = f.size();
  if (sz && sz < 512) {
    char b[512]; size_t r = f.read((uint8_t*)b, sz); b[r] = '\0';
    long lg = jLong(b, "lang", currentLang);
    if (lg >= 0 && lg < LANG_COUNT) currentLang = (LangID)lg;
    cfg.blPresetIdx = (uint8_t)constrain(jLong(b, "bl_idx", cfg.blPresetIdx), 0L, 3L);
    uint8_t p[4];
    if (jArr(b, "presets", p, 4) == 4) for (int i = 0; i < 4; i++) cfg.blPresets[i] = constrain(p[i], 15, 255);
    cfg.blDim     = (uint8_t)constrain(jLong(b, "dim", cfg.blDim), 0L, 255L);
    cfg.dimSec    = (uint16_t)constrain(jLong(b, "dim_sec", cfg.dimSec), 0L, 3600L);
    cfg.sleepSec  = (uint16_t)constrain(jLong(b, "sleep_sec", cfg.sleepSec), 0L, 86400L);
    cfg.sleepMode = (uint8_t)constrain(jLong(b, "sleep_mode", cfg.sleepMode), 0L, 2L);
    cfg.tzMin     = (int16_t)constrain(jLong(b, "tz_min", cfg.tzMin), -720L, 840L);
    cfg.cacheSec  = (uint16_t)constrain(jLong(b, "cache_sec", cfg.cacheSec), 30L, 600L);
  }