/*
 * ╔══════════════════════════════════════════════════════════════════════╗
 * ║        SMART CITY — ESP32  v7.0  (AUTO ENTRY/EXIT + MANUAL EXTRA)    ║
 * ║  Connect → WiFi: SmartCity-ESP32  pass: smartcity123                 ║
 * ║  Browser → http://192.168.4.1                                        ║
 * ║                                                                      ║
 * ║  PIN MAP:                                                            ║
 * ║   GPIO  2 → DHT11         GPIO  4 → Servo Entry (AUTO)               ║
 * ║   GPIO  3 → Buzzer        GPIO 16 → Servo Exit (AUTO)                ║
 * ║   GPIO 12 → Gate Entry IR GPIO 17 → Servo Extra (MANUAL)             ║
 * ║   GPIO 13 → Gate Exit IR                                             ║
 * ║                                                                      ║
 * ║  IR SENSORS (INPUTS):     LED PAIRS (OUTPUTS):                       ║
 * ║   GPIO 25 → IR_A           GPIO 14 → LEDs 1+2                        ║
 * ║   GPIO 26 → IR_B           GPIO 15 → LEDs 3+4                        ║
 * ║   GPIO 27 → IR_C           GPIO 21 → LEDs 5+6                        ║
 * ║                                                                      ║
 * ║  SENSORS:                                                            ║
 * ║   GPIO 33 → Water Level   GPIO 34 → Soil ADC                         ║
 * ║   GPIO 35 → Fire ADC      GPIO 32 → Relay Pump                       ║
 * ╚══════════════════════════════════════════════════════════════════════╝
 */

#include <Wire.h>
#include <ESP32Servo.h>
#include <DHT.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>

// ── Hotspot ──────────────────────────────────────────
const char*     AP_SSID     = "SmartCity-ESP32";
const char*     AP_PASSWORD = "smartcity123";
const IPAddress AP_IP  (192,168,4,1);
const IPAddress AP_GW  (192,168,4,1);
const IPAddress AP_MASK(255,255,255,0);

WebServer        httpServer(80);
WebSocketsServer wsServer(81);

// ── Pins ─────────────────────────────────────────────
#define PIN_DHT           2
#define DHT_TYPE          DHT11
#define PIN_SERVO_ENTRY   4
#define PIN_SERVO_EXIT   16
#define PIN_SERVO_EXTRA  17  

// 3 IR sensors (Inputs)
#define PIN_IR_A   25  
#define PIN_IR_B   26  
#define PIN_IR_C   27  

// 3 LED Pair Pins (Outputs)
#define PIN_LED_A  14  
#define PIN_LED_B  15  
#define PIN_LED_C  21  

// Gate IRs
#define PIN_IR_ENTRY  12
#define PIN_IR_EXIT   13

// Environment
#define PIN_SOIL       34   
#define PIN_FIRE       35   
#define PIN_WATER      33
#define PIN_RELAY      32   
#define PIN_BUZZER      3   

// ── Constants ────────────────────────────────────────
#define MAX_SLOTS        6
#define SOIL_THRESHOLD 500
#define SERVO_OPEN      90
#define SERVO_CLOSE      0
#define GATE_OPEN_MS  2000
#define WS_INTERVAL    200

// ── Hardware objects ─────────────────────────────────
Servo             servoEntry, servoExit, servoExtra; 
DHT               dht(PIN_DHT, DHT_TYPE);

// ── State ────────────────────────────────────────────
int  slotsAvailable = MAX_SLOTS;

// IR sensor readings
bool irA = false, irB = false, irC = false;

enum GateState { IDLE, OPEN_G };
GateState     entryState = IDLE, exitState = IDLE;
unsigned long entryAt = 0, exitAt = 0;

float temperature = 25.0f, humidity = 60.0f;
int   soilValue   = 400;
bool  waterLevel  = false, fire = false, pumpOn = false;

// Manual overrides from dashboard
bool manualBuzzer = false;
bool manualPump   = false;
bool manualLedA   = false;
bool manualLedB   = false;
bool manualLedC   = false;

unsigned long lastWsMs  = 0;
unsigned long lastDhtMs = 0;

// ═══════════════════════════════════════════════════
//  DASHBOARD HTML 
// ═══════════════════════════════════════════════════
static const char DASHBOARD_HTML[] PROGMEM = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0">
<title>Smart City</title>
<style>
:root{
  --bg:#04080f;--card:#0c1525;--c2:#101d30;--bd:#162035;--bd2:#1e3050;
  --cy:#00e5ff;--or:#ff9100;--gr:#00e676;--rd:#ff1744;--yw:#ffd600;--pu:#d500f9;
  --tx:#cde4ff;--mu:#3a5a80;--m2:#5a7a9f;
  --fn:'Courier New',Courier,monospace;
}
*{margin:0;padding:0;box-sizing:border-box;}
body{background:var(--bg);color:var(--tx);font-family:var(--fn);font-size:12px;overflow-x:hidden;}
body::before{content:'';position:fixed;inset:0;
  background-image:radial-gradient(circle,rgba(0,229,255,.04) 1px,transparent 1px);
  background-size:28px 28px;pointer-events:none;z-index:0;}
.z{position:relative;z-index:1;}

.top{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:8px;
  padding:10px 16px;background:rgba(8,15,28,.98);border-bottom:1px solid var(--bd2);
  position:sticky;top:0;z-index:100;}
.top::after{content:'';position:absolute;bottom:0;left:0;right:0;height:1px;
  background:linear-gradient(90deg,transparent,var(--cy),transparent);}
.brand{display:flex;align-items:center;gap:10px;}
.hex{width:36px;height:42px;background:linear-gradient(135deg,var(--cy),#0050ff);
  clip-path:polygon(50% 0%,100% 25%,100% 75%,50% 100%,0% 75%,0% 25%);
  display:flex;align-items:center;justify-content:center;
  font-size:11px;font-weight:900;color:#000;animation:hg 3s ease-in-out infinite;}
@keyframes hg{0%,100%{filter:drop-shadow(0 0 6px var(--cy))}50%{filter:drop-shadow(0 0 20px var(--cy));}}
.bname{font-size:16px;font-weight:900;letter-spacing:3px;color:var(--cy);}
.bsub{font-size:9px;color:var(--m2);letter-spacing:2px;margin-top:2px;}
.pills{display:flex;gap:5px;flex-wrap:wrap;}
.pill{padding:3px 9px;border-radius:2px;font-size:9px;font-weight:700;letter-spacing:1px;
  border:1px solid;display:flex;align-items:center;gap:4px;}
.pc{border-color:var(--cy);color:var(--cy);background:rgba(0,229,255,.08);}
.pg{border-color:var(--gr);color:var(--gr);background:rgba(0,230,118,.08);}
.pr{border-color:var(--rd);color:var(--rd);background:rgba(255,23,68,.08);}
.py{border-color:var(--yw);color:var(--yw);background:rgba(255,214,0,.08);}
.dot{width:5px;height:5px;border-radius:50%;background:currentColor;animation:bk 1s ease-in-out infinite;}
@keyframes bk{0%,100%{opacity:1}50%{opacity:.2}}
.clk{font-size:18px;font-weight:700;color:var(--cy);letter-spacing:2px;min-width:80px;text-align:right;}

.main{padding:10px;display:flex;flex-direction:column;gap:9px;}
.row{display:grid;gap:9px;}
.r4{grid-template-columns:repeat(4,1fr);}
.r3{grid-template-columns:repeat(3,1fr);}
.r2{grid-template-columns:2fr 1fr;}
.r2e{grid-template-columns:1fr 1fr;}

.card{background:var(--card);border:1px solid var(--bd);border-radius:3px;
  padding:12px;position:relative;overflow:hidden;}
.card::before{content:'';position:absolute;top:0;left:0;right:0;height:1px;
  background:linear-gradient(90deg,transparent,var(--bd2),transparent);}
.acy::after,.aor::after,.agr::after,.ard::after,.ayw::after,.apu::after{
  content:'';position:absolute;top:0;left:0;width:3px;height:100%;}
.acy::after{background:linear-gradient(180deg,var(--cy),transparent);}
.aor::after{background:linear-gradient(180deg,var(--or),transparent);}
.agr::after{background:linear-gradient(180deg,var(--gr),transparent);}
.ard::after{background:linear-gradient(180deg,var(--rd),transparent);}
.ayw::after{background:linear-gradient(180deg,var(--yw),transparent);}
.apu::after{background:linear-gradient(180deg,var(--pu),transparent);}

.ct{font-size:9px;font-weight:700;letter-spacing:2px;color:var(--m2);text-transform:uppercase;
  margin-bottom:8px;display:flex;align-items:center;justify-content:space-between;}
.mb{font-size:30px;font-weight:900;line-height:1;}
.mu{font-size:12px;font-weight:400;margin-left:2px;}
.ms{font-size:10px;color:var(--m2);margin-top:4px;}
.badge{display:inline-flex;align-items:center;gap:4px;padding:2px 7px;border-radius:2px;
  font-size:9px;font-weight:700;letter-spacing:.5px;border:1px solid;margin-top:5px;}
.bok{color:var(--gr);border-color:var(--gr);background:rgba(0,230,118,.1);}
.bwn{color:var(--yw);border-color:var(--yw);background:rgba(255,214,0,.1);}
.ber{color:var(--rd);border-color:var(--rd);background:rgba(255,23,68,.1);}
.bin{color:var(--cy);border-color:var(--cy);background:rgba(0,229,255,.1);}

.sdiv{font-size:9px;letter-spacing:3px;color:var(--cy);text-transform:uppercase;
  display:flex;align-items:center;gap:10px;margin:3px 0;}
.sdiv::after{content:'';flex:1;height:1px;background:linear-gradient(90deg,var(--bd2),transparent);}

.ir-grid{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;}
.ir-pair{background:var(--c2);border:1px solid var(--bd);border-radius:3px;
  padding:10px;text-align:center;transition:all .3s;}
.ir-pair.active{border-color:var(--rd);background:rgba(255,23,68,.08);}
.ir-pair.manual{border-color:var(--yw);background:rgba(255,214,0,.08);}
.ir-lbl{font-size:9px;color:var(--m2);margin-bottom:6px;letter-spacing:1px;}
.ir-sensor{font-size:11px;font-weight:700;margin-bottom:6px;}
.led-pair{display:flex;justify-content:center;gap:6px;margin-bottom:6px;}
.led{width:14px;height:14px;border-radius:50%;border:2px solid;transition:all .3s;}
.led.on{background:var(--rd);border-color:var(--rd);box-shadow:0 0 8px var(--rd);}
.led.on-m{background:var(--yw);border-color:var(--yw);box-shadow:0 0 8px var(--yw);}
.led.off{background:transparent;border-color:var(--bd2);}
.ir-slots{font-size:9px;color:var(--m2);}

.ctrl-g{display:grid;grid-template-columns:repeat(3,1fr);gap:7px;}
.cbtn{display:flex;flex-direction:column;align-items:center;gap:5px;padding:10px 6px;
  border-radius:3px;border:1px solid var(--bd2);cursor:pointer;transition:all .2s;
  background:var(--c2);font-size:9px;font-weight:700;letter-spacing:1px;
  text-transform:uppercase;color:var(--m2);user-select:none;}
.cbtn:hover{border-color:var(--cy);color:var(--cy);}
.cbtn.on-cy{border-color:var(--cy);color:var(--cy);background:rgba(0,229,255,.1);box-shadow:0 0 10px rgba(0,229,255,.2);}
.cbtn.on-rd{border-color:var(--rd);color:var(--rd);background:rgba(255,23,68,.1);box-shadow:0 0 10px rgba(255,23,68,.2);}
.cbtn.on-pu{border-color:var(--pu);color:var(--pu);background:rgba(213,0,249,.1);box-shadow:0 0 10px rgba(213,0,249,.2);}
.cico{font-size:20px;line-height:1;}
.cst{font-size:8px;opacity:.7;margin-top:2px;}

.led-ctrl-row{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-top:6px;}
.led-cbtn{display:flex;flex-direction:column;align-items:center;gap:4px;padding:7px 4px;
  border-radius:3px;border:1px solid var(--bd2);cursor:pointer;transition:all .2s;
  background:var(--c2);font-size:8px;font-weight:700;color:var(--m2);}
.led-cbtn.on{border-color:var(--yw);color:var(--yw);background:rgba(255,214,0,.1);box-shadow:0 0 8px rgba(255,214,0,.2);}
.led-circle{width:14px;height:14px;border-radius:50%;border:2px solid currentColor;transition:all .2s;}
.led-cbtn.on .led-circle{background:var(--yw);box-shadow:0 0 6px var(--yw);}

.etbl{width:100%;border-collapse:collapse;}
.etbl th{text-align:left;padding:5px 7px;font-size:9px;color:var(--m2);
  letter-spacing:1px;border-bottom:1px solid var(--bd);font-weight:700;}
.etbl td{padding:5px 7px;border-bottom:1px solid rgba(22,32,53,.5);font-size:10px;vertical-align:middle;}
.etbl tr:hover td{background:var(--c2);}

.lbox{height:160px;overflow-y:auto;display:flex;flex-direction:column;gap:2px;}
.lbox::-webkit-scrollbar{width:3px;}
.lbox::-webkit-scrollbar-thumb{background:var(--bd2);}
.le{display:grid;grid-template-columns:60px 1fr 48px;gap:5px;
  padding:3px 7px;border-left:2px solid;background:var(--c2);
  border-radius:0 2px 2px 0;}
.le.ok{border-color:var(--gr)}.le.er{border-color:var(--rd)}.le.in{border-color:var(--cy);}
.lt{color:var(--mu);font-size:9px;}.lm{font-size:10px;line-height:1.4;}
.ltg{font-size:8px;font-weight:700;padding:1px 4px;border-radius:2px;text-align:center;}

.wtbl{width:100%;border-collapse:collapse;font-size:10px;}
.wtbl th{text-align:left;padding:5px 7px;font-size:9px;color:var(--m2);
  border-bottom:1px solid var(--bd);font-weight:700;}
.wtbl td{padding:4px 7px;border-bottom:1px solid rgba(22,32,53,.4);vertical-align:middle;}
.wtbl tr:hover td{background:var(--c2);}
.wp{font-weight:700;color:var(--cy);}
canvas{display:block;}

@media(max-width:900px){.r4,.r3{grid-template-columns:1fr 1fr;}}
@media(max-width:550px){.r4,.r3,.r2,.r2e{grid-template-columns:1fr;}.ctrl-g{grid-template-columns:1fr 1fr;}}
</style>
</head>
<body>
<div class="z">

<div class="top">
  <div class="brand">
    <div class="hex">SC</div>
    <div>
      <div class="bname">SMART CITY<span style="color:var(--or)">·AI</span></div>
      <div class="bsub">HOTSPOT · 192.168.4.1 · PORT 81</div>
    </div>
  </div>
  <div class="pills">
    <div class="pill pc" id="wsp"><span class="dot"></span>CONNECTING...</div>
    <div class="pill pc" id="upp">UP:--</div>
  </div>
  <div class="clk" id="clk">--:--:--</div>
</div>

<div class="main">

<div class="row r4">
  <div class="card acy">
    <div class="ct">🅿 Slots</div>
    <div class="mb" id="m-sl" style="color:var(--cy)">--<span class="mu">/6</span></div>
    <div class="ms">Occ: <span id="m-oc">-</span>%</div>
    <div class="badge bok" id="b-sl">● NORMAL</div>
  </div>
  <div class="card aor">
    <div class="ct">🌡 Temperature</div>
    <div class="mb" id="m-tp" style="color:var(--or)">--<span class="mu">°C</span></div>
    <div class="ms">Humidity: <span id="m-hm">--</span>%</div>
    <div class="badge bok" id="b-tp">● OK</div>
  </div>
  <div class="card ard">
    <div class="ct">⚠ Alerts</div>
    <div style="font-size:24px;text-align:center;margin:2px 0;" id="fi-i">✅</div>
    <div style="text-align:center;font-size:11px;margin-bottom:6px;" id="fi-t">No fire</div>
  </div>
  <div class="card ayw">
    <div class="ct">💧 Soil &amp; Pump</div>
    <div class="mb" id="m-so" style="color:var(--yw)">--</div>
    <div class="ms">Pump: <span id="m-pm">OFF</span></div>
    <div class="badge bok" id="b-so">● DRY</div>
  </div>
</div>

<div class="row r2">
  <div class="card acy">
    <div class="ct">📡 Live Sensor Feed</div>
    <canvas id="lc" height="110"></canvas>
  </div>
  <div class="card agr">
    <div class="ct">💡 Code-Controlled LEDs</div>
    <div class="ir-grid" id="ir-map">
      <div class="ir-pair" id="ir-a">
        <div class="ir-lbl">IN:25 → OUT:14</div>
        <div class="ir-sensor" id="ira-st" style="color:var(--gr)">FREE</div>
        <div class="led-pair">
          <div class="led off" id="led-1"></div><div class="led off" id="led-2"></div>
        </div>
      </div>
      <div class="ir-pair" id="ir-b">
        <div class="ir-lbl">IN:26 → OUT:15</div>
        <div class="ir-sensor" id="irb-st" style="color:var(--gr)">FREE</div>
        <div class="led-pair">
          <div class="led off" id="led-3"></div><div class="led off" id="led-4"></div>
        </div>
      </div>
      <div class="ir-pair" id="ir-c">
        <div class="ir-lbl">IN:27 → OUT:21</div>
        <div class="ir-sensor" id="irc-st" style="color:var(--gr)">FREE</div>
        <div class="led-pair">
          <div class="led off" id="led-5"></div><div class="led off" id="led-6"></div>
        </div>
      </div>
    </div>
  </div>
</div>

<div class="sdiv">Manual Control Panel</div>
<div class="row r2e">
  <div class="card aor">
    <div class="ct">🎮 Gate &amp; System Controls</div>
    <!-- Entry/Exit Gates removed from Dashboard, only Extra Gate remains -->
    <div class="ctrl-g">
      <div class="cbtn" id="cb-ax" onclick="gate('extra')"><div class="cico">⚙️</div><div>Extra Gate</div><div class="cst" id="cs-ax">CLOSED</div></div>
      <div class="cbtn" id="cb-bz" onclick="buzz()"><div class="cico">🔔</div><div>Buzzer Test</div><div class="cst" id="cs-bz">OFF</div></div>
      <div class="cbtn" id="cb-pm" onclick="pump()"><div class="cico">💧</div><div>Water Pump</div><div class="cst" id="cs-pm">OFF</div></div>
    </div>
  </div>

  <div class="card ayw">
    <div class="ct">💡 Software LED Overrides</div>
    <div class="led-ctrl-row">
      <div class="led-cbtn" id="lc-a" onclick="led('a')"><div class="led-circle"></div><div>Slots 1+2<br>(Pin 14)</div></div>
      <div class="led-cbtn" id="lc-b" onclick="led('b')"><div class="led-circle"></div><div>Slots 3+4<br>(Pin 15)</div></div>
      <div class="led-cbtn" id="lc-c" onclick="led('c')"><div class="led-circle"></div><div>Slots 5+6<br>(Pin 21)</div></div>
    </div>
  </div>
</div>

<div class="sdiv">Wiring / Connections Map</div>
<div class="card acy">
  <div class="ct">🔌 Refined Component Connections</div>
  <div style="overflow-x:auto;">
    <table class="wtbl">
      <thead><tr><th>GPIO</th><th>Dir</th><th>Component</th><th>Pin</th><th>Notes</th></tr></thead>
      <tbody>
        <tr><td class="wp">25</td><td>IN</td><td>IR_A Sensor</td><td>OUT</td><td>Reads Slot 1+2 State</td></tr>
        <tr><td class="wp">14</td><td>OUT</td><td>LED Pair A</td><td>Anode(+)</td><td>Drives Slot 1+2 LEDs</td></tr>
        <tr><td class="wp">26</td><td>IN</td><td>IR_B Sensor</td><td>OUT</td><td>Reads Slot 3+4 State</td></tr>
        <tr><td class="wp">15</td><td>OUT</td><td>LED Pair B</td><td>Anode(+)</td><td>Drives Slot 3+4 LEDs</td></tr>
        <tr><td class="wp">27</td><td>IN</td><td>IR_C Sensor</td><td>OUT</td><td>Reads Slot 5+6 State</td></tr>
        <tr><td class="wp">21</td><td>OUT</td><td>LED Pair C</td><td>Anode(+)</td><td>Drives Slot 5+6 LEDs</td></tr>
        <tr><td class="wp">35</td><td>ADC</td><td>Fire Sensor</td><td>AO</td><td>Triggers Buzzer on GPIO3</td></tr>
        <tr><td class="wp">3</td><td>OUT</td><td>Buzzer</td><td>+</td><td>Active Buzzer. Auto ON if Fire</td></tr>
        <tr><td class="wp">12</td><td>IN</td><td>IR Entry</td><td>OUT</td><td>Gate Entry Trigger</td></tr>
        <tr><td class="wp">13</td><td>IN</td><td>IR Exit</td><td>OUT</td><td>Gate Exit Trigger</td></tr>
        <tr><td class="wp">4</td><td>OUT</td><td>Servo Entry</td><td>SIG</td><td>PWM Output (Auto by IR)</td></tr>
        <tr><td class="wp">16</td><td>OUT</td><td>Servo Exit</td><td>SIG</td><td>PWM Output (Auto by IR)</td></tr>
        <tr><td class="wp">17</td><td>OUT</td><td><span style="color:var(--pu)">Servo Extra</span></td><td>SIG</td><td>Manual Gate from Dashboard</td></tr>
      </tbody>
    </table>
  </div>
</div>

<div class="card acy">
  <div class="ct">📋 Event Log</div>
  <div class="lbox" id="lbox"></div>
</div>

</div></div>

<script>
const CH={t:[],h:[],s:[]};
for(let i=0;i<40;i++){CH.t.push(25);CH.h.push(60);CH.s.push(6);}
const C={bz:false,pm:false,la:false,lb:false,lc:false};
let ws2, ok=false;

function conn(){
  ws2=new WebSocket('ws://'+location.hostname+':81/');
  ws2.onopen=()=>{ok=true;set('wsp','pg','WS OK');log('Connected','ok','WS');};
  ws2.onclose=()=>{ok=false;set('wsp','pr','WS LOST');setTimeout(conn,3000);};
  ws2.onmessage=(e)=>{ try{render(JSON.parse(e.data));}catch(x){} };
}
function send(o){ if(ws2&&ok) ws2.send(JSON.stringify(o)); }

function render(d){
  if(d.uptime_ms!=null){
    const u=Math.floor(d.uptime_ms/1000);
    ge('upp').textContent='UP:'+pad(Math.floor(u/3600))+':'+pad(Math.floor((u%3600)/60))+':'+pad(u%60);
  }
  const sl=d.slots??6, oc=Math.round(((6-sl)/6)*100);
  ge('m-sl').innerHTML=sl+'<span class="mu">/6</span>';
  ge('m-oc').textContent=oc;
  const tp=+(d.temp??0),hm=+(d.hum??0);
  ge('m-tp').innerHTML=tp.toFixed(1)+'<span class="mu">°C</span>';
  ge('m-hm').textContent=hm.toFixed(0);
  ge('m-so').textContent=d.soil??'--';
  const pm=d.pump===1;
  ge('m-pm').textContent=pm?'ON':'OFF'; ge('m-pm').style.color=pm?'var(--cy)':'var(--m2)';
  renderIR(d.ir_a??0, d.ir_b??0, d.ir_c??0);
  
  const fr=d.fire===1;
  ge('fi-i').textContent=fr?'🔥':'✅';
  ge('fi-t').textContent=fr?'🚨 FIRE! BUZZER ON':'No fire';
  ge('fi-t').style.color=fr?'var(--rd)':'var(--gr)';
  
  push(CH.t,tp); push(CH.h,hm); push(CH.s,sl);
  drawChart();
}

function renderIR(a,b,c){
  const upd=(id,st,m)=>{
    const el=ge('ir-'+id), lbl=ge('ir'+id+'-st');
    const l1=ge('led-'+(id==='a'?1:id==='b'?3:5)), l2=ge('led-'+(id==='a'?2:id==='b'?4:6));
    if(m){ el.className='ir-pair manual'; lbl.textContent='MANUAL ON'; lbl.style.color='var(--yw)'; l1.className=l2.className='led on-m'; }
    else if(st){ el.className='ir-pair active'; lbl.textContent='OCCUPIED'; lbl.style.color='var(--rd)'; l1.className=l2.className='led on'; }
    else{ el.className='ir-pair'; lbl.textContent='FREE'; lbl.style.color='var(--gr)'; l1.className=l2.className='led off'; }
  };
  upd('a',a,C.la); upd('b',b,C.lb); upd('c',c,C.lc);
}

function drawChart(){
  const cv=ge('lc'); if(!cv) return;
  cv.width=cv.offsetWidth; cv.height=110;
  const c=cv.getContext('2d'),W=cv.width,H=110;
  const pl=24,pr=6,pt=5,pb=12,pw=W-pl-pr,ph=H-pt-pb;
  c.clearRect(0,0,W,H);
  c.strokeStyle='rgba(22,32,53,.8)'; c.lineWidth=.5;
  for(let i=0;i<=4;i++){const y=pt+(ph/4)*i;c.beginPath();c.moveTo(pl,y);c.lineTo(W-pr,y);c.stroke();}
  [{d:CH.t,mn:10,mx:60,col:'#ff6d00'},{d:CH.h,mn:20,mx:100,col:'#00e5ff'},{d:CH.s,mn:0,mx:6,col:'#00e676'}].forEach(s=>{
    const n=s.d.length; if(n<2) return;
    const pts=s.d.map((v,i)=>({x:pl+(i/(n-1))*pw,y:pt+ph-Math.max(0,Math.min(1,(v-s.mn)/(s.mx-s.mn)))*ph}));
    c.beginPath(); pts.forEach((p,i)=>i?c.lineTo(p.x,p.y):c.moveTo(p.x,p.y));
    c.strokeStyle=s.col; c.lineWidth=1.5; c.stroke();
  });
}

function gate(w){
  const k='cb-ax', ks='cs-ax';
  if(!ge(k)) return;
  const nst=!ge(k).className.includes('on-pu');
  
  ge(k).className='cbtn '+(nst?'on-pu':''); 
  ge(ks).textContent=nst?'OPEN':'CLOSED';
  
  send({cmd:'gate',which:w,state:nst?1:0}); 
  log('Extra Gate → '+(nst?'OPEN':'CLOSED'),'in','CTRL');
}

function buzz(){ C.bz=!C.bz; ge('cb-bz').className='cbtn '+(C.bz?'on-rd':''); ge('cs-bz').textContent=C.bz?'TEST ON':'OFF'; send({cmd:'buzzer',state:C.bz?1:0}); log('Buzzer Test → '+(C.bz?'ON':'OFF'),'in','CTRL'); }
function pump(){ C.pm=!C.pm; ge('cb-pm').className='cbtn '+(C.pm?'on-cy':''); ge('cs-pm').textContent=C.pm?'ON':'OFF'; send({cmd:'pump',state:C.pm?1:0}); log('Pump → '+(C.pm?'ON':'OFF'),'in','CTRL'); }
function led(pair){
  const ck='l'+pair; C[ck]=!C[ck];
  ge('lc-'+pair).className='led-cbtn '+(C[ck]?'on':'');
  send({cmd:'led',pair:pair,state:C[ck]?1:0}); log('LED Software Override '+pair.toUpperCase()+' → '+(C[ck]?'ON':'OFF'),'in','LED');
}

function log(msg,type,tag){
  const b=ge('lbox'); const e=document.createElement('div'); e.className='le '+type;
  e.innerHTML='<span class="lt">'+new Date().toTimeString().slice(0,8)+'</span><span class="lm">'+msg+'</span><span class="ltg '+type+'">'+tag+'</span>';
  b.prepend(e); if(b.children.length>40) b.lastChild.remove();
}
const ge=id=>document.getElementById(id);
const pad=n=>String(n).padStart(2,'0');
function push(arr,v){arr.push(v);if(arr.length>40)arr.shift();}
function set(id,cls,txt){ge(id).className='pill p'+cls;ge(id).innerHTML='<span class="dot"></span>'+txt;}
setInterval(()=>{ ge('clk').textContent=new Date().toTimeString().slice(0,8); },1000);
window.addEventListener('load',()=>{ drawChart(); conn(); });
</script>
</body>
</html>
)=====";

// ═══════════════════════════════════════════════════
//  WEBSOCKET EVENT HANDLER
// ═══════════════════════════════════════════════════
void onWsEvent(uint8_t id, WStype_t type, uint8_t* payload, size_t len) {
  if (type == WStype_TEXT) {
    StaticJsonDocument<128> cmd;
    if (deserializeJson(cmd, payload, len)) return;
    const char* c = cmd["cmd"] | "";

    if (!strcmp(c,"gate")) {
      const char* w = cmd["which"] | "";
      int st = cmd["state"] | 0;
      
      // التحكم اليدوي بقى للسيرفو الإضافي بس
      if (!strcmp(w,"extra")) {
        if (st == 1) servoExtra.write(SERVO_OPEN);
        else servoExtra.write(SERVO_CLOSE);
      }
    }
    else if (!strcmp(c,"buzzer")) {
      manualBuzzer = (cmd["state"]|0)==1;
    }
    else if (!strcmp(c,"pump")) {
      manualPump = (cmd["state"]|0)==1;
      digitalWrite(PIN_RELAY, manualPump ? HIGH : LOW);
    }
    else if (!strcmp(c,"led")) {
      const char* pair = cmd["pair"] | "";
      int st = cmd["state"] | 0;
      if (!strcmp(pair,"a"))      manualLedA = (st==1);
      else if (!strcmp(pair,"b")) manualLedB = (st==1);
      else if (!strcmp(pair,"c")) manualLedC = (st==1);
    }
  }
}

// ═══════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(200);

  dht.begin();

  servoEntry.attach(PIN_SERVO_ENTRY); servoEntry.write(SERVO_CLOSE);
  servoExit.attach(PIN_SERVO_EXIT);   servoExit.write(SERVO_CLOSE);
  servoExtra.attach(PIN_SERVO_EXTRA); servoExtra.write(SERVO_CLOSE); // السيرفو التالت

  // IR sensors as INPUT
  pinMode(PIN_IR_A, INPUT);
  pinMode(PIN_IR_B, INPUT);
  pinMode(PIN_IR_C, INPUT);
  pinMode(PIN_IR_ENTRY, INPUT);
  pinMode(PIN_IR_EXIT,  INPUT);

  // LEDs as OUTPUT 
  pinMode(PIN_LED_A, OUTPUT); digitalWrite(PIN_LED_A, LOW);
  pinMode(PIN_LED_B, OUTPUT); digitalWrite(PIN_LED_B, LOW);
  pinMode(PIN_LED_C, OUTPUT); digitalWrite(PIN_LED_C, LOW);

  // Environment
  pinMode(PIN_WATER,   INPUT);
  pinMode(PIN_RELAY,   OUTPUT); digitalWrite(PIN_RELAY,   LOW);
  pinMode(PIN_BUZZER,  OUTPUT); digitalWrite(PIN_BUZZER,  LOW);

  // WiFi AP
  WiFi.mode(WIFI_AP);
  WiFi.setTxPower(WIFI_POWER_19_5dBm); 
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);
  WiFi.softAP(AP_SSID, AP_PASSWORD);

  // HTTP
  httpServer.on("/", HTTP_GET, [](){ httpServer.send_P(200, "text/html", DASHBOARD_HTML); });
  httpServer.begin();

  // WebSocket
  wsServer.begin();
  wsServer.onEvent(onWsEvent);

  delay(2000);
  float t=dht.readTemperature(), h=dht.readHumidity();
  if(!isnan(t)&&!isnan(h)){ temperature=t; humidity=h; }

  lastWsMs=lastDhtMs=millis();
}

// ═══════════════════════════════════════════════════
//  LOOP
// ═══════════════════════════════════════════════════
void loop() {
  unsigned long now = millis();
  wsServer.loop();
  httpServer.handleClient();

  // ── 1. READ IR SENSORS & DRIVE LEDS DIRECTLY BY CODE ──
  irA = (digitalRead(PIN_IR_A) == HIGH);
  digitalWrite(PIN_LED_A, (irA || manualLedA) ? HIGH : LOW);

  irB = (digitalRead(PIN_IR_B) == HIGH);
  digitalWrite(PIN_LED_B, (irB || manualLedB) ? HIGH : LOW);

  irC = (digitalRead(PIN_IR_C) == HIGH);
  digitalWrite(PIN_LED_C, (irC || manualLedC) ? HIGH : LOW);

  int occPairs = (irA?1:0) + (irB?1:0) + (irC?1:0);
  slotsAvailable = constrain(MAX_SLOTS - (occPairs * 2), 0, MAX_SLOTS);

  // ── 2. ENTRY GATE LOGIC (AUTO ONLY) ──
  bool entTrig = (digitalRead(PIN_IR_ENTRY) == HIGH);
  if (entryState==IDLE && entTrig && slotsAvailable>0) {
    servoEntry.write(SERVO_OPEN); entryAt=now; entryState=OPEN_G;
  } else if (entryState==OPEN_G && now-entryAt>=GATE_OPEN_MS) {
    servoEntry.write(SERVO_CLOSE); entryState=IDLE;
  }

  // ── 3. EXIT GATE LOGIC (AUTO ONLY) ──
  bool extTrig = (digitalRead(PIN_IR_EXIT) == HIGH);
  if (exitState==IDLE && extTrig) {
    servoExit.write(SERVO_OPEN); exitAt=now; exitState=OPEN_G;
  } else if (exitState==OPEN_G && now-exitAt>=GATE_OPEN_MS) {
    servoExit.write(SERVO_CLOSE); exitState=IDLE;
  }

  // ── 4. SOIL / PUMP ──
  soilValue  = analogRead(PIN_SOIL);
  waterLevel = (digitalRead(PIN_WATER) == HIGH);
  if (!manualPump) {
    pumpOn = (soilValue < SOIL_THRESHOLD && waterLevel);
    digitalWrite(PIN_RELAY, pumpOn ? HIGH : LOW);
  }

  // ── 5. FIRE / BUZZER (Direct Logic) ──
  fire = (analogRead(PIN_FIRE) > 2000);
  if (fire) {
    digitalWrite(PIN_BUZZER, HIGH); 
  } else if (!manualBuzzer) {
    digitalWrite(PIN_BUZZER, LOW);
  }

  // ── 6. DHT ──
  if (now - lastDhtMs >= 2000) {
    lastDhtMs=now;
    float t=dht.readTemperature(), h=dht.readHumidity();
    if (!isnan(t)&&!isnan(h)) { temperature=t; humidity=h; }
  }

  // ── 7. WS BROADCAST ──
  if (now - lastWsMs >= WS_INTERVAL) {
    lastWsMs=now;
    StaticJsonDocument<256> doc;
    doc["uptime_ms"] = now;
    doc["slots"]     = slotsAvailable;
    doc["ir_a"]      = irA ? 1 : 0;
    doc["ir_b"]      = irB ? 1 : 0;
    doc["ir_c"]      = irC ? 1 : 0;
    if (!isnan(temperature)) doc["temp"] = round(temperature*10)/10.0;
    if (!isnan(humidity))    doc["hum"]  = (int)humidity;
    doc["soil"]      = soilValue;
    doc["pump"]      = (pumpOn||manualPump) ? 1 : 0;
    doc["fire"]      = fire ? 1 : 0;
    String j; j.reserve(256);
    serializeJson(doc,j);
    wsServer.broadcastTXT(j);
  }
}