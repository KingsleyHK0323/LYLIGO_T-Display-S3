#include "web_panel.h"
#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <stdio.h>
#include <time.h>
#include "../app_state.h"
#include "../config.h"
#include "../hal/power.h"
#include "../i18n.h"
#include "../storage/storage.h"
#include "../ui/ui_common.h"
#include "../utils.h"
#include "wifi_ntp.h"

static WebServer webServer(80);

// ========================= Web Control Panel (PROGMEM, Zero CDN) =========================
static const char WEB_INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>T-Display-S3 Control</title>
<style>
  :root{--bg:#0b0f14;--card:#131922;--bd:#232d3b;--tx:#e8eef7;--dim:#8e9db2;--cy:#00c8ff;--gr:#2ee88a;--am:#ffbe0b;--rd:#ff5c5c;--pu:#b388ff;--or:#ff9e43;--bl:#4d94ff;--tl:#00d4b8}
  *{box-sizing:border-box;margin:0;padding:0}
  body{background:var(--bg);color:var(--tx);font-family:system-ui,-apple-system,sans-serif;padding:12px;max-width:760px;margin:auto;font-size:14px}
  header{display:flex;justify-content:space-between;align-items:center;padding:8px 4px 12px;border-bottom:1px solid var(--bd);margin-bottom:12px;flex-wrap:wrap;gap:6px}
  h1{font-size:17px;letter-spacing:.4px}
  .meta{color:var(--dim);font-size:12px}
  .dot{display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:5px;background:var(--rd)}
  .dot.on{background:var(--gr)}
  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:8px;margin-bottom:10px}
  .card{background:var(--card);border:1px solid var(--bd);border-radius:8px;padding:10px 12px}
  .lbl{font-size:11px;color:var(--dim);text-transform:uppercase;letter-spacing:.5px}
  .val{font-size:20px;font-weight:700;margin-top:2px}
  .sub{font-size:11px;color:var(--dim);margin-top:2px}
  .bar{height:5px;background:#1e2631;border-radius:3px;overflow:hidden;margin-top:6px}
  .bar>i{display:block;height:100%;width:0%}
  .chart{display:flex;align-items:flex-end;gap:2px;height:62px;padding-top:8px;border-bottom:1px solid var(--bd)}
  .chart b{flex:1;background:var(--cy);min-height:1px;border-radius:1px 1px 0 0}
  .row{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px;align-items:center}
  button{background:#1d2633;color:var(--tx);border:1px solid var(--bd);border-radius:6px;padding:7px 11px;cursor:pointer;font-size:12px}
  button:hover{border-color:var(--cy)}
  button.act{background:var(--bl);border-color:var(--bl);color:#fff}
  button.warn{border-color:var(--rd);color:#ffb0b0}
  label{display:flex;flex-direction:column;font-size:11px;color:var(--dim);gap:3px;min-width:110px;flex:1}
  input,select{background:#0e131b;color:var(--tx);border:1px solid var(--bd);border-radius:5px;padding:6px;font-size:13px}
  input[type=range]{padding:0;width:100%}
  .msg{font-size:12px;color:var(--gr);min-height:16px;margin-top:6px}
  .hint{font-size:11px;color:var(--dim);margin-top:8px;line-height:1.45}
</style>
</head>
<body>
<header>
  <div><h1><span id="wDot" class="dot"></span>T-Display-S3</h1><div class="meta" id="netInfo">Loading...</div></div>
  <div class="meta" style="text-align:right"><div id="ntpTime" style="font-size:16px;color:var(--cy);font-weight:600">--:--:--</div><div id="upTime">UP --:--:--</div></div>
</header>

<div class="grid">
  <div class="card"><div class="lbl">CPU</div><div class="val" id="vCpu">--%</div><div class="bar"><i id="bCpu" style="background:var(--cy)"></i></div></div>
  <div class="card"><div class="lbl">Temp</div><div class="val" id="vTemp">--°C</div><div class="bar"><i id="bTemp" style="background:var(--am)"></i></div></div>
  <div class="card"><div class="lbl">Heap</div><div class="val" id="vHeap">--K</div><div class="sub" id="sHeap"></div><div class="bar"><i id="bHeap" style="background:var(--pu)"></i></div></div>
  <div class="card"><div class="lbl">PSRAM</div><div class="val" id="vPs">--K</div><div class="sub" id="sPs"></div><div class="bar"><i id="bPs" style="background:var(--or)"></i></div></div>
  <div class="card"><div class="lbl">Battery</div><div class="val" id="vBat">--V</div><div class="sub" id="sBat"></div><div class="bar"><i id="bBat" style="background:var(--gr)"></i></div></div>
  <div class="card"><div class="lbl">Cache</div><div class="val" id="vCache">--</div><div class="sub" id="sCache"></div></div>
</div>

<div class="card" style="margin-bottom:10px">
  <div class="lbl">CPU Trace (48 samples)</div>
  <div class="chart" id="chart"></div>
</div>

<div class="card" style="margin-bottom:10px">
  <div class="lbl">Quick Actions</div>
  <div class="row">
    <button onclick="act('save')">Save Cache</button>
    <button onclick="act('ntp')">Sync NTP</button>
    <button onclick="act('reconnect')">Reconnect Wi-Fi</button>
    <button onclick="act('lang')">Toggle EN/繁中</button>
    <button onclick="act('wake')">Wake Screen</button>
    <button onclick="act('sleep')">Sleep Now</button>
    <button class="warn" onclick="if(confirm('Open Wi-Fi Setup AP (web panel stops temporarily)?'))act('portal')">Wi-Fi Portal</button>
  </div>
  <div class="lbl" style="margin-top:12px">Active Brightness: <span id="blVal">--</span>/255</div>
  <div class="row">
    <button id="p0" onclick="setPreset(0)">P1</button>
    <button id="p1" onclick="setPreset(1)">P2</button>
    <button id="p2" onclick="setPreset(2)">P3</button>
    <button id="p3" onclick="setPreset(3)">P4</button>
    <input id="blSlider" type="range" min="15" max="255" style="flex:1;min-width:140px"
      onpointerdown="blDrag=true" onpointerup="blDrag=false" onpointercancel="blDrag=false"
      oninput="slideBl(this.value,0)" onchange="blDrag=false;slideBl(this.value,1)">
  </div>
  <div class="msg" id="msg"></div>
</div>

<div class="card">
  <div class="lbl">Power, Brightness &amp; Time Config (/config.json)</div>
  <form onsubmit="saveCfg(event)">
    <div class="row">
      <label>P1 (15-255)<input id="cp0" type="number" min="15" max="255" required></label>
      <label>P2 (15-255)<input id="cp1" type="number" min="15" max="255" required></label>
      <label>P3 (15-255)<input id="cp2" type="number" min="15" max="255" required></label>
      <label>P4 (15-255)<input id="cp3" type="number" min="15" max="255" required></label>
    </div>
    <div class="row">
      <label>Dim Level (0-255)<input id="cDim" type="number" min="0" max="255" required></label>
      <label>Dim Delay (s,0=off)<input id="cDimS" type="number" min="0" max="3600" required></label>
      <label>Sleep Delay (s,0=off)<input id="cSlpS" type="number" min="0" max="86400" required></label>
      <label>Sleep Mode
        <select id="cMode">
          <option value="0">0: Night (Screen Off)</option>
          <option value="1">1: Light Sleep</option>
          <option value="2">2: Deep Sleep</option>
        </select>
      </label>
    </div>
    <div class="row">
      <label>TZ Offset (min, HKT=480)<input id="cTz" type="number" min="-720" max="840" required></label>
      <label>Cache Interval (s)<input id="cInt" type="number" min="30" max="600" required></label>
      <button type="submit" class="act" style="align-self:flex-end">Save Config</button>
    </div>
  </form>
  <div class="hint">Device UI: Quick cycle (A) = Overview (1/3) &rarr; Battery (2/3) &rarr; Wi-Fi (3/3). B always returns to Menu. System, Tracker &amp; Remote open from Menu only.</div>
</div>

<script>
const $=id=>document.getElementById(id);
let blDrag=false,blTmr=null;
function say(t,ok=true){$('msg').style.color=ok?'var(--gr)':'var(--am)';$('msg').textContent=t;}
async function act(cmd,extra=''){
  try{
    const r=await fetch('/api/action?cmd='+cmd+extra,{method:'POST'});
    if(!r.ok) throw new Error();
    const j=await r.json();
    say(j.msg||('OK: '+cmd),j.ok);
    if(cmd!=='portal'&&cmd!=='sleep') setTimeout(loadStatus,350);
  }catch(e){say('Request failed',false);}
}
function setPreset(i){act('bl','&preset='+i);}
function slideBl(v,sv){
  $('blVal').textContent=v;
  clearTimeout(blTmr);
  const send=()=>fetch('/api/action?cmd=bl&level='+encodeURIComponent(v)+'&save='+sv,{method:'POST'})
    .then(r=>r.json()).then(j=>{if(sv&&j.ok)say('Saved active preset: '+j.bl+'/255',true);})
    .catch(()=>say('Brightness update failed',false));
  if(sv) send(); else blTmr=setTimeout(send,80);
}
async function loadCfg(){
  try{
    const r=await fetch('/api/config');
    if(!r.ok) throw new Error();
    const c=await r.json();
    for(let i=0;i<4;i++)$('cp'+i).value=c.presets[i];
    $('cDim').value=c.dim;$('cDimS').value=c.dim_sec;$('cSlpS').value=c.sleep_sec;
    $('cMode').value=c.sleep_mode;$('cTz').value=c.tz_min;$('cInt').value=c.cache_sec;
  }catch(e){say('Config load failed',false);}
}
async function saveCfg(e){
  e.preventDefault();
  try{
    const p=new URLSearchParams({
      p0:$('cp0').value,p1:$('cp1').value,p2:$('cp2').value,p3:$('cp3').value,
      dim:$('cDim').value,dim_sec:$('cDimS').value,sleep_sec:$('cSlpS').value,
      sleep_mode:$('cMode').value,tz_min:$('cTz').value,cache_sec:$('cInt').value
    });
    const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:p});
    if(!r.ok) throw new Error();
    const j=await r.json();
    say(j.ok?'Config saved to /config.json':'Save failed',j.ok);
    if(j.ok) loadCfg();
    loadStatus();
  }catch(e){say('Config save failed',false);}
}
async function loadStatus(){
  try{
    const r=await fetch('/api/status');
    if(!r.ok) return;
    const s=await r.json();
    $('wDot').className='dot'+(s.wifi?' on':'');
    $('netInfo').textContent=(s.wifi?s.ssid+' · '+s.ip+' · '+s.rssi+' dBm':'Offline')+' · '+s.lang;
    $('ntpTime').textContent=s.time_str||'--:--:--';
    $('upTime').textContent='UP '+s.uptime;
    $('vCpu').textContent=s.cpu.toFixed(1)+'%';
    $('bCpu').style.width=Math.min(100,s.cpu)+'%';
    $('bCpu').style.background=s.cpu>=80?'var(--rd)':s.cpu>=50?'var(--am)':'var(--cy)';
    $('vTemp').textContent=s.temp.toFixed(1)+'°C';
    $('bTemp').style.width=Math.max(0,Math.min(100,(s.temp-10)/70*100))+'%';
    $('vHeap').textContent=Math.round(s.heap_free/1024)+'K';
    $('sHeap').textContent='of '+Math.round(s.heap_total/1024)+'K';
    $('bHeap').style.width=(s.heap_total?((1-s.heap_free/s.heap_total)*100):0)+'%';
    $('vPs').textContent=s.psram_total?Math.round(s.psram_free/1024)+'K':'N/A';
    $('sPs').textContent=s.psram_total?'of '+Math.round(s.psram_total/1024)+'K':'';
    $('bPs').style.width=(s.psram_total?((1-s.psram_free/s.psram_total)*100):0)+'%';
    $('vBat').textContent=s.bat_v.toFixed(2)+'V';
    $('sBat').textContent=s.bat_pct+'% · ADC '+s.bat_raw;
    $('bBat').style.width=s.bat_pct+'%';
    $('bBat').style.background=s.bat_pct<20?'var(--rd)':s.bat_pct<45?'var(--am)':'var(--gr)';
    $('vCache').textContent=s.fs?('#'+s.cache_saves):'ERR';
    $('sCache').textContent=s.cache_ts_str||'--';
    if(!blDrag){
      $('blVal').textContent=s.bl;
      $('blSlider').value=s.bl_target;
    }
    for(let i=0;i<4;i++)$('p'+i).className=(i===s.bl_preset)?'act':'';
    const ch=$('chart');
    ch.innerHTML=s.hist.map(v=>`<b style="height:${Math.max(2,v)}%;background:${v>=80?'var(--rd)':v>=50?'var(--am)':'var(--cy)'}"></b>`).join('');
  }catch(e){}
}
loadCfg();loadStatus();setInterval(loadStatus,2000);
</script>
</body>
</html>
)rawliteral";

// ========================= HTTP Handlers & Server Lifecycle =========================
static void handleRoot() {
  webServer.send_P(200, "text/html; charset=utf-8", WEB_INDEX_HTML);
}

static void handleApiConfigGet() {
  char buf[280];
  snprintf(buf, sizeof(buf),
    "{\"lang\":%u,\"bl_preset\":%u,\"presets\":[%u,%u,%u,%u],"
    "\"dim\":%u,\"dim_sec\":%u,\"sleep_sec\":%u,\"sleep_mode\":%u,"
    "\"tz_min\":%d,\"cache_sec\":%u}",
    (unsigned)currentLang, (unsigned)(cfg.blActivePreset % 4),
    (unsigned)cfg.blPresets[0], (unsigned)cfg.blPresets[1],
    (unsigned)cfg.blPresets[2], (unsigned)cfg.blPresets[3],
    (unsigned)cfg.blDim, (unsigned)cfg.dimSec, (unsigned)cfg.sleepSec,
    (unsigned)cfg.sleepMode, (int)cfg.tzOffsetMin, (unsigned)cfg.cacheIntervalSec);
  webServer.send(200, "application/json", buf);
}

static void handleApiConfigPost() {
  if (webServer.hasArg("p0")) cfg.blPresets[0] = (uint8_t)constrain(webServer.arg("p0").toInt(), 15L, 255L);
  if (webServer.hasArg("p1")) cfg.blPresets[1] = (uint8_t)constrain(webServer.arg("p1").toInt(), 15L, 255L);
  if (webServer.hasArg("p2")) cfg.blPresets[2] = (uint8_t)constrain(webServer.arg("p2").toInt(), 15L, 255L);
  if (webServer.hasArg("p3")) cfg.blPresets[3] = (uint8_t)constrain(webServer.arg("p3").toInt(), 15L, 255L);
  if (webServer.hasArg("dim"))        cfg.blDim = (uint8_t)constrain(webServer.arg("dim").toInt(), 0L, 255L);
  if (webServer.hasArg("dim_sec"))    cfg.dimSec = (uint16_t)constrain(webServer.arg("dim_sec").toInt(), 0L, 3600L);
  if (webServer.hasArg("sleep_sec"))  cfg.sleepSec = (uint16_t)constrain(webServer.arg("sleep_sec").toInt(), 0L, 86400L);
  if (webServer.hasArg("sleep_mode")) cfg.sleepMode = (uint8_t)constrain(webServer.arg("sleep_mode").toInt(), 0L, 2L);
  if (webServer.hasArg("cache_sec"))  cfg.cacheIntervalSec = (uint16_t)constrain(webServer.arg("cache_sec").toInt(), 30L, 600L);

  bool tzChanged = false;
  if (webServer.hasArg("tz_min")) {
    int16_t newTz = (int16_t)constrain(webServer.arg("tz_min").toInt(), -720L, 840L);
    if (newTz != cfg.tzOffsetMin) { cfg.tzOffsetMin = newTz; tzChanged = true; }
  }
  bool ok = saveConfig();
  if (!nightOff) {
    backlightLevel = currentActiveBrightness();
    analogWrite(LCD_BL, backlightLevel);
  }
  if (tzChanged) startNtpSync();
  lastActivityTime = millis();
  needsFullRedraw = true;
  webServer.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

static void handleApiStatus() {
  bool connected = (WiFi.status() == WL_CONNECTED);
  char ssidEsc[80];
  jsonEscapeStr(connected ? WiFi.SSID().c_str() : "-", ssidEsc, sizeof(ssidEsc));

  char upBuf[16], timeBuf[24], cacheTsBuf[24];
  formatUptime(upBuf, sizeof(upBuf));
  formatEpochFull(time(nullptr), timeBuf, sizeof(timeBuf));
  formatEpochFull(cacheSaveEpoch, cacheTsBuf, sizeof(cacheTsBuf));

  char histBuf[220];
  int hp = 0;
  for (uint8_t i = 0; i < cpuHistCount && hp < (int)sizeof(histBuf) - 6; i++) {
    int idx = (int)cpuHistIdx - cpuHistCount + i;
    while (idx < 0) idx += CPU_HIST_LEN;
    hp += snprintf(histBuf + hp, sizeof(histBuf) - hp, (i == 0) ? "%u" : ",%u", (unsigned)cpuHist[idx % CPU_HIST_LEN]);
  }
  histBuf[hp] = '\0';

  char buf[960];
  snprintf(buf, sizeof(buf),
    "{\"wifi\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,"
    "\"lang\":\"%s\",\"time_str\":\"%s\",\"uptime\":\"%s\","
    "\"cpu\":%.1f,\"temp\":%.1f,\"heap_free\":%lu,\"heap_total\":%lu,"
    "\"psram_free\":%lu,\"psram_total\":%lu,"
    "\"bat_v\":%.2f,\"bat_pct\":%d,\"bat_raw\":%u,"
    "\"fs\":%s,\"cache_saves\":%lu,\"cache_ts_str\":\"%s\","
    "\"bl\":%u,\"bl_target\":%u,\"bl_preset\":%u,\"hist\":[%s]}",
    connected ? "true" : "false", ssidEsc,
    connected ? WiFi.localIP().toString().c_str() : "0.0.0.0",
    connected ? WiFi.RSSI() : 0,
    (currentLang == LANG_EN) ? "EN" : "ZH-TW",
    timeBuf, upBuf,
    cpuLoad, temperature, (unsigned long)freeHeap, (unsigned long)totalHeap,
    (unsigned long)freePsram, (unsigned long)totalPsram,
    batteryVoltage, batteryPercent, (unsigned)batteryAdcRaw,
    fsMounted ? "true" : "false", (unsigned long)cacheSaveCount, cacheTsBuf,
    (unsigned)backlightLevel, (unsigned)currentActiveBrightness(),
    (unsigned)(cfg.blActivePreset % 4), histBuf);
  webServer.send(200, "application/json", buf);
}

static void handleApiAction() {
  String cmd = webServer.arg("cmd");
  const LangStrings* s = &STR[currentLang];

  if (cmd == "save") {
    bool ok = saveCache();
    char t[32]; snprintf(t, sizeof(t), s->toastSavedFmt, (unsigned long)cacheSaveCount);
    if (ok) requestToast(t, UI_GREEN, 1600);
    webServer.send(200, "application/json", ok ? "{\"ok\":true,\"msg\":\"Cache saved\"}" : "{\"ok\":false,\"msg\":\"LittleFS failed\"}");
  } else if (cmd == "ntp") {
    startNtpSync();
    requestToast(s->toastNtpSync, UI_CYAN, 1500);
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"NTP sync requested\"}");
  } else if (cmd == "lang") {
    #if HAS_CJK_FONT
      currentLang = (currentLang == LANG_EN) ? LANG_ZH_TW : LANG_EN;
      saveConfig();
      needsFullRedraw = true;
      webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Language toggled\"}");
    #else
      webServer.send(200, "application/json", "{\"ok\":false,\"msg\":\"Missing cjk_font12.h\"}");
    #endif
  } else if (cmd == "wake") {
    wakeBacklight(millis());
    lcdDrawCurrentView();
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Screen awake\"}");
  } else if (cmd == "bl") {
    if (webServer.hasArg("preset")) {
      cfg.blActivePreset = (uint8_t)constrain(webServer.arg("preset").toInt(), 0L, 3L);
      nightOff = false;
      backlightLevel = currentActiveBrightness();
      analogWrite(LCD_BL, backlightLevel);
      saveConfig();
    } else if (webServer.hasArg("level")) {
      uint8_t lv = (uint8_t)constrain(webServer.arg("level").toInt(), 15L, 255L);
      nightOff = false;
      backlightLevel = lv;
      analogWrite(LCD_BL, backlightLevel);
      if (webServer.arg("save") == "1") {
        cfg.blPresets[cfg.blActivePreset % 4] = lv;
        saveConfig();
      }
    }
    lastActivityTime = millis();
    needsFullRedraw = true;
    char resp[88];
    snprintf(resp, sizeof(resp), "{\"ok\":true,\"bl\":%u,\"preset\":%u,\"msg\":\"Brightness updated\"}",
             (unsigned)backlightLevel, (unsigned)(cfg.blActivePreset % 4));
    webServer.send(200, "application/json", resp);
  } else if (cmd == "reconnect") {
    wifiReconnectRequested = true;
    deferredActionMs = millis() + 150;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Reconnecting Wi-Fi...\"}");
  } else if (cmd == "sleep") {
    requestToast(s->toastSleep, UI_PURPLE, 1000);
    sleepRequested = true;
    deferredActionMs = millis() + 180;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Entering sleep...\"}");
  } else if (cmd == "portal") {
    wifiPortalRequested = true;
    deferredActionMs = millis() + 180;
    webServer.send(200, "application/json", "{\"ok\":true,\"msg\":\"Opening Setup AP...\"}");
  } else {
    webServer.send(400, "application/json", "{\"ok\":false,\"msg\":\"Unknown cmd\"}");
  }
}

void startWebServer() {
  if (webServerRunning) return;
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/api/status", HTTP_GET, handleApiStatus);
  webServer.on("/api/config", HTTP_GET, handleApiConfigGet);
  webServer.on("/api/config", HTTP_POST, handleApiConfigPost);
  webServer.on("/api/action", HTTP_POST, handleApiAction);
  webServer.begin();
  webServerRunning = true;
  if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
}

void stopWebServer() {
  if (!webServerRunning) return;
  webServer.stop();
  webServerRunning = false;
  if (currentView == VIEW_WIFI || currentView == VIEW_REMOTE) needsFullRedraw = true;
}

void pollWebServer() {
  if (webServerRunning) webServer.handleClient();
}
