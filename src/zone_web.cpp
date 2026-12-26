/*
 *  Zone status LAN page — direct loop reading, no panel.
 *
 *  Successor to web_status.cpp (kept as the keybus-web reference env) after
 *  the PC1555 was retired. Same idea: the ESP32 serves its own status page,
 *  no MQTT, no broker, no Home Assistant, no cloud. Open http://dsc.local/
 *  (or the IP printed on serial) from any browser on the LAN.
 *
 *  Shows each zone's state and live voltage — the voltage column is the
 *  threshold-verification tool, not decoration. Arming logic is deliberately
 *  absent: this is a sensor, not an alarm.
 *
 *  Build:  cp include/secrets.h.example include/secrets.h   (then edit it)
 *          pio run -e web -t upload -t monitor
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <esp_task_wdt.h>
#include "secrets.h"
#include "zones.h"

WebServer server(80);


// ---------------------------------------------------------------- page ----

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Zone Status</title>
<style>
:root{color-scheme:light dark;--bg:#f6f6f7;--card:#fff;--fg:#16171a;--dim:#6b6f76;
--line:#e3e4e8;--ok:#1a7f4b;--warn:#b8860b;--bad:#c0392b;--okbg:#e7f5ee;--badbg:#fdecea;
--warnbg:#fdf6e3}
@media(prefers-color-scheme:dark){:root{--bg:#0f1012;--card:#17191c;--fg:#e8e9ea;
--dim:#9aa0a6;--line:#2a2d31;--ok:#4ade80;--warn:#fbbf24;--bad:#f87171;
--okbg:#132218;--badbg:#2a1416;--warnbg:#2a2210}}
*{box-sizing:border-box}
body{margin:0;padding:1.25rem;background:var(--bg);color:var(--fg);
font:16px/1.5 -apple-system,BlinkMacSystemFont,"Segoe UI",system-ui,sans-serif}
.wrap{max-width:640px;margin:0 auto}
h1{font-size:1.1rem;margin:0 0 1rem;letter-spacing:.02em;color:var(--dim);font-weight:600}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;
padding:1rem;margin-bottom:1rem}
.state{font-size:1.6rem;font-weight:650;margin:0}
.sub{color:var(--dim);font-size:.9rem;margin:.25rem 0 0}
.zones{display:grid;gap:.5rem}
.z{display:flex;justify-content:space-between;align-items:center;gap:.5rem;
padding:.55rem .7rem;border:1px solid var(--line);border-radius:8px;font-size:.9rem}
.z b{font-weight:500;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.z .mv{color:var(--dim);font-size:.8rem;font-variant-numeric:tabular-nums}
.tag{font-size:.72rem;text-transform:uppercase;letter-spacing:.06em;
padding:.15rem .45rem;border-radius:5px;white-space:nowrap}
.closed{background:var(--okbg);color:var(--ok)}
.open{background:var(--badbg);color:var(--bad)}
.tamper{background:var(--warnbg);color:var(--warn)}
.sys{display:flex;flex-wrap:wrap;gap:.4rem 1.25rem;font-size:.88rem;color:var(--dim)}
.sys span b{font-weight:600}
.good{color:var(--ok)}.bad{color:var(--bad)}.warn{color:var(--warn)}
</style></head><body><div class="wrap">
<h1>Zone Status</h1>

<div class="card">
  <p class="state" id="state">Connecting…</p>
  <p class="sub" id="sub">&nbsp;</p>
</div>

<div class="card"><div class="zones" id="zones"></div></div>

<div class="card"><div class="sys" id="sys"></div></div>

<script>
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));}
const cls={closed:'closed',OPEN:'open','SHORT/tamper':'tamper'};
const $=id=>document.getElementById(id);
const names=a=>a.map(z=>z.name).join(', ');
// "All closed" is only ever shown when every zone positively reads closed and
// the reading is fresh. Anything else says what is wrong.
function headline(d){
  const is=s=>d.zones.filter(z=>z.state===s);
  const tamper=is('SHORT/tamper'),open=is('OPEN'),
    odd=d.zones.filter(z=>!['closed','OPEN','SHORT/tamper'].includes(z.state));
  const also=odd.length?' · check wiring: '+names(odd):'';
  if(!d.sampling||!d.zones.length)return['Not reading zones','bad','The board is up but has stopped sampling'];
  if(tamper.length)return['TAMPER','bad',names(tamper)+(open.length?' · open: '+names(open):'')+also];
  if(open.length)return['Open','warn',names(open)+also];
  if(odd.length)return['Check wiring','bad',names(odd)];
  return['All closed','good','Every zone reads closed'];
}
function show(h){$('state').textContent=h[0];$('state').className='state '+h[1];$('sub').textContent=h[2];}
let misses=0,lastOk=0;
async function tick(){
  const stop=new AbortController(),timer=setTimeout(()=>stop.abort(),3000);
  try{
    const r=await fetch('/api/status',{cache:'no-store',signal:stop.signal});
    const d=await r.json();
    misses=0;lastOk=Date.now();$('zones').style.opacity='';
    show(headline(d));
    $('zones').innerHTML=d.zones.map(z=>
      `<div class="z"><b>${esc(z.name)}</b><span class="mv">${z.mv} mV</span>`+
      `<span class="tag ${cls[z.state]||'tamper'}">${esc(z.state)}</span></div>`).join('');
    $('sys').innerHTML=[
      ['Uptime',d.uptime,true],
      ['WiFi',d.rssi+' dBm',d.rssi>-75],
      ['Last reading',d.ageMs+' ms ago',d.sampling]
    ].map(([l,v,ok])=>`<span>${l}: <b class="${ok?'good':'bad'}">${esc(String(v))}</b></span>`).join('');
  }catch(e){
    if(++misses>2){
      $('zones').style.opacity='.4';
      show(['No contact','bad',lastOk?'Zones below are from '+new Date(lastOk).toLocaleTimeString()
        :'The zone reader is not answering']);
    }
  }
  clearTimeout(timer);
  setTimeout(tick,1500);
}
tick();
</script></div></body></html>)HTML";


// ---------------------------------------------------------------- json ----

static String uptimeString() {
  unsigned long s = millis() / 1000;
  char buf[24];
  snprintf(buf, sizeof(buf), "%lud %luh %lum", s / 86400, (s % 86400) / 3600, (s % 3600) / 60);
  return String(buf);
}

static void handleStatus() {
  String j;
  j.reserve(512);
  j += "{\"zones\":[";
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (i) j += ',';
    j += "{\"n\":";       j += (i + 1);
    j += ",\"name\":\"";  j += kZones[i].name;
    j += "\",\"state\":\""; j += zoneStateName(zoneState(i));
    j += "\",\"mv\":";    j += zoneMv(i);
    j += '}';
  }
  j += "],\"uptime\":\"" + uptimeString() + "\"";
  j += ",\"rssi\":";  j += WiFi.RSSI();
  j += ",\"ageMs\":";  j += zonesAgeMs();
  j += ",\"sampling\":"; j += zonesHealthy() ? "true" : "false";
  j += '}';

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}


// ---------------------------------------------------------------- wifi ----

// Never waits. The zones are read whether or not there is a network, and the
// page comes up by itself when the router does (after a power cut, say).
static void serviceWifi() {
  static bool wasUp = false, mdnsUp = false;
  static unsigned long lastTry = millis();

  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wasUp) {
    Serial.print(F("WiFi up: http://"));
    Serial.println(WiFi.localIP());
    if (!mdnsUp && MDNS.begin(MDNS_HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      mdnsUp = true;
    }
    if (mdnsUp) Serial.printf("Also at: http://%s.local/\n", MDNS_HOSTNAME);
  }
  if (!up && wasUp) Serial.println(F("WiFi lost"));
  if (up) lastTry = millis();
  wasUp = up;

  if (!up && millis() - lastTry > 30000) {
    lastTry = millis();
    Serial.println(F("WiFi down, trying again"));
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}


// --------------------------------------------------------------- setup ----

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();

  zonesBegin();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);   // GPIO 36 (zone 5): see the note in zones.h
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();

  // Restart if this loop hangs. 60 s because WebServer can legitimately sit
  // for several seconds on a client that stops talking.
  esp_task_wdt_init(60, true);
  enableLoopWDT();

  Serial.println(F("Zone reader online."));
}


void loop() {
  zonesPoll([](const ZoneEvent& e) {
    Serial.printf("[%10lu ms] zone %u  %-16s %s -> %s  (%u mV)\n",
                  (unsigned long)e.ms, e.idx + 1, kZones[e.idx].name,
                  zoneStateName(e.from), zoneStateName(e.to), e.mv);
  });
  server.handleClient();
  serviceWifi();
}
