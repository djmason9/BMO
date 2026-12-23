// web.h - WiFi + a phone-friendly control page.
//
// WiFi is set up from the phone, never built into the firmware:
// with no WiFi saved (or the saved one out of reach) the board makes its own open network "BMO".
// Join it on the phone; the setup page pops up (or open http://192.168.4.1/wifi), pick your WiFi
// from the list and type its password. It is saved on the board (Preferences "bmo": ssid/pass),
// the board restarts, joins your WiFi and is at http://bmo.local (the IP is also shown on screen
// at boot). The controls work in both modes.
//
// Include after faceShow/facePoke, talk.h, beginDuel() and the canvas `g`.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>

#define WEB_HOST    "bmo"
#define WEB_AP_SSID "BMO"
// Hotspot mode because the saved WiFi was out of reach: restart and try it again after this long,
// unless a phone is joined to the hotspot
#define WEB_AP_RETRY_MS (5UL * 60 * 1000)

static WebServer web(80);
static DNSServer webDns;
static bool webApMode = false;
static bool webHaveSaved = false; // a home WiFi is saved on the board
static String webScanOpts;        // network list rows for the setup page, from the last WiFi scan
// Last time the phone page talked to us (it polls every 1.5 s while open)
static uint32_t webLastUse = 0;
#define WEB_IN_USE_MS 20000
// Signed: a request handled after `now` was read must still count as in use (not wrap to 'long ago')
bool webInUse(uint32_t now) { return webLastUse && (int32_t)(now - webLastUse) < WEB_IN_USE_MS; }

static const char *const EXPR_NAMES[EXPR_COUNT] = {
  "Neutral", "Smile", "Happy", "Content", "Surprised", "Smirk", "Sad", "Sleepy", "Wink", "Love",
  "Laugh", "Dizzy", "Meh", "Angry", "Shocked", "Whistle", "Skeptical", "Cry", "Nervous", "Excited",
  "Silly", "Delight", "Grin", "Cheer", "Scared", "Asleep", "D:"};

#include "web_page.h" // WEB_PAGE + WEB_ICON_PNG

// Setup page (the hotspot's sign-in page): nearby networks as a tappable list (radio buttons, so it
// works even where scripts or <datalist> don't, like the iPhone WiFi sign-in pop-up).
static const char WEB_WIFI_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>BMO WiFi</title>
<style>*{box-sizing:border-box}body{margin:0;padding:18px;font:16px -apple-system,system-ui,sans-serif;background:#e9f7ef;color:#0e1a18}
h2{margin:4px 0 6px;font:800 24px ui-rounded,-apple-system,system-ui,sans-serif;color:#287052}p{margin:6px 0 12px;font-size:14px;color:#123d34}
.box{background:#fff;border-radius:18px;padding:12px;margin:12px 0;box-shadow:0 1px 3px #0001}
.n{display:flex;align-items:center;gap:10px;padding:12px;margin:4px 0;border-radius:12px;background:#e9f7ef;font-size:16px}
.n input{width:20px;height:20px;margin:0;accent-color:#287052}.n:has(input:checked){background:#287052;color:#fff}
.n span{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.sig{display:inline-flex;align-items:flex-end;gap:2px;height:14px}.sig i{width:4px;background:currentColor;border-radius:1px;opacity:.2}.sig i.on{opacity:.9}
input[type=text],input[type=password]{display:block;width:100%;font:inherit;padding:12px 14px;margin:8px 0;border:0;border-radius:14px;background:#e9f7ef;box-shadow:inset 0 1px 3px #0002}
button{display:block;width:100%;font:inherit;font-weight:700;padding:14px;margin:10px 0 0;border:0;border-radius:16px;background:#287052;color:#fff;box-shadow:inset 0 -3px 0 #0003}
a{color:#287052;font-weight:600}.chk{display:flex;align-items:center;gap:8px;font-size:14px}</style></head><body>
<h2>&#x1F4F6; Hi! Let's get BMO online</h2>
<p>1. Tap your home WiFi &nbsp; 2. Type its password &nbsp; 3. Save. BMO restarts and is then at <b>http://bmo.local</b>. (2.4 GHz networks only.)</p>
<form method="POST" action="/wifi"><div class="box">)HTML";
static const char WEB_WIFI_PAGE2[] PROGMEM = R"HTML(
<input type="text" name="s2" placeholder="Not listed? Type the WiFi name" autocapitalize="none" autocorrect="off" autocomplete="off">
<p style="margin:4px 2px 0"><a href="/wifi?scan=1">&#x1F504; Scan again</a></p></div>
<div class="box"><input type="password" name="p" id="p" placeholder="WiFi password (required)" required minlength="8" autocapitalize="none" autocorrect="off" autocomplete="off">
<label class="chk"><input type="checkbox" onchange="document.getElementById('p').type=this.checked?'text':'password'">Show password</label>
<button>Save &amp; restart</button></div></form>
<form method="POST" action="/wifi"><input type="hidden" name="forget" value="1"><button style="background:#ee5d5d">Forget saved WiFi</button></form>
<p style="text-align:center;margin-top:16px"><a href="/">Back to BMO's controls</a></p></body></html>)HTML";

// Scan for networks and keep them as list rows for the setup page (strongest first, no duplicates or hidden ones)
static void webScan()
{
  int n = WiFi.scanNetworks();
  webScanOpts = "";
  String seen = "\n";
  int shown = 0;
  for (int i = 0; i < n && shown < 25; i++)
  {
    String s = WiFi.SSID(i);
    if (!s.length() || seen.indexOf("\n" + s + "\n") >= 0) continue;
    seen += s + "\n";
    String e = s;
    e.replace("&", "&amp;"); e.replace("\"", "&quot;"); e.replace("<", "&lt;");
    int r = WiFi.RSSI(i), bars = r > -55 ? 4 : r > -67 ? 3 : r > -78 ? 2 : 1;
    String sig = "<b class=\"sig\">";
    for (int k = 1; k <= 4; k++) sig += String("<i") + (k <= bars ? " class=\"on\"" : "") + " style=\"height:" + String(k * 25) + "%\"></i>";
    sig += "</b>";
    webScanOpts += "<label class=\"n\"><input type=\"radio\" name=\"s\" value=\"" + e + "\"" + (shown ? "" : " checked") + "><span>" +
                   (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "" : "&#x1F512; ") + e + "</span>" + sig + "</label>";
    shown++;
  }
  if (!shown) webScanOpts = "<p>BMO can't hear any networks. Tap <b>Scan again</b>, or type the name below.</p>";
  WiFi.scanDelete();
  Serial.printf("WiFi scan: %d networks\n", n);
}

static String webJsonEsc(const String &s)
{
  String o;
  for (unsigned i = 0; i < s.length(); i++)
  {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

static void webSendState()
{
  webLastUse = millis();
  String net = webApMode ? String("Hotspot " WEB_AP_SSID " (192.168.4.1)")
                         : WiFi.SSID() + " - " + WiFi.localIP().toString() + " / " WEB_HOST ".local";
  String text = talkCurrent();
  text.replace("\\", "\\\\"); text.replace("\"", "\\\"");
  String j = "{\"expr\":" + String((int)faceExpression()) + ",\"theme\":" + String((int)faceThemeIndex()) + ",\"talking\":" + (talkActive() ? "true" : "false") +
             ",\"duel\":" + (duelActive() ? "true" : "false") + ",\"bath\":" + (bathActive() ? "true" : "false") + ",\"asleep\":" + (bmoIsAsleep() ? "true" : "false") + ",\"vol\":" + String(audioVolume()) + ",\"led\":" + String(ledBrightness()) + ",\"sound\":" + (audioBusy() ? "true" : "false") + ",\"lvl\":" + String(audioLvl) + ",\"text\":\"" + text + "\",\"net\":\"" + webJsonEsc(net) + "\",\"ap\":" + (webApMode ? "true" : "false") +
             ",\"ssid\":\"" + (webApMode ? String("") : webJsonEsc(WiFi.SSID())) + "\",\"ip\":\"" + (webApMode ? String("192.168.4.1") : WiFi.localIP().toString()) +
             "\",\"rssi\":" + String(webApMode ? 0 : WiFi.RSSI()) + "}";
  web.send(200, "application/json", j);
}

// Big two-line message on the screen (boot / WiFi status).
// ---- WiFi setup screen ----
// A little BMO face on the left with a WiFi signal coming off its head, and what to do on the right.
// Shown while connecting at boot, and the whole time BMO is in hotspot (setup) mode.
enum WebMood : uint8_t { WM_SMILE, WM_OH, WM_FLAT, WM_GRIN };
enum WebSetup : uint8_t { WS_NONE, WS_WAIT, WS_PHONE, WS_SAVED };
static WebSetup webSetup = WS_NONE;
static bool webSetupHidden = false; // BOOT button pressed: show the face instead (until something changes)
static String webFailedSsid;        // saved WiFi that couldn't be reached at boot

// bars: how many of the 3 signal arcs are lit (the rest are drawn faint)
static void webDrawSetup(uint8_t bars, WebMood mood, const char *l1, const String &l2, const char *l3, const String &l4, const String &hint)
{
  const FaceTheme &t = faceTheme();
  uint16_t ink = t.ink, faint = faceMix565(t.ink, t.bg, 60);
  g->fillScreen(t.bg);
  // signal: a dot (BMO's antenna) and 3 arcs above it
  const int cx = 68, ay = 70;
  g->fillCircle(cx, ay, 6, ink);
  for (int i = 0; i < 3; i++)
  {
    int r = 16 + i * 14;
    g->fillArc(cx, ay, r + 6, r, 225, 315, i < bars ? ink : faint);
  }
  // face: eyes + mouth, below the signal
  const int fy = 104;
  g->fillRoundRect(cx - 30, fy - 8, 9, 16, 4, ink);
  g->fillRoundRect(cx + 21, fy - 8, 9, 16, 4, ink);
  if (mood == WM_SMILE) g->fillArc(cx, fy + 8, 14, 10, 20, 160, ink);
  else if (mood == WM_GRIN) { g->fillArc(cx, fy + 10, 15, 0, 0, 180, ink); g->fillArc(cx, fy + 10, 11, 0, 30, 150, t.fill); }
  else if (mood == WM_OH) g->fillCircle(cx, fy + 18, 6, ink);
  else g->fillRoundRect(cx - 10, fy + 16, 20, 4, 2, ink);
  // text, right column
  const int tx = 140;
  g->setTextColor(ink);
  g->setTextSize(2); g->setCursor(tx, 22); g->print(l1);
  g->setTextSize(3); g->setCursor(tx, 46); g->print(l2);
  g->setTextSize(2); g->setCursor(tx, 86); g->print(l3);
  g->setTextSize(2); g->setCursor(tx, 110); g->print(l4);
  if (hint.length())
  {
    g->setTextSize(1);
    g->setCursor((FACE_SCREEN_W - hint.length() * 6) / 2, 152); g->print(hint);
  }
  g->flush();
}
static String webShort(const String &s, unsigned n) { return s.length() <= n ? s : s.substring(0, n - 1) + "~"; }

// Whole-screen messages at boot (not hotspot mode)
static void webDrawConnecting(const String &ssid, uint32_t now)
{
  webDrawSetup((now / 350) % 4, WM_OH, "Joining", webShort(ssid, 10), "", "", "");
}

// Hotspot mode: keeps the setup screen up to date. Returns true while it owns the screen.
bool webSetupActive() { return webApMode && !webSetupHidden; }
void webSetupHide() { webSetupHidden = true; }
void webSetupFrame(uint32_t now)
{
  static uint32_t lastAt = 0;
  static uint8_t lastKey = 0xFF;
  WebSetup st = webSetup == WS_SAVED ? WS_SAVED : WiFi.softAPgetStationNum() ? WS_PHONE : WS_WAIT;
  if (st != webSetup) { webSetup = st; webSetupHidden = false; } // phone joined/left: show it again
  if (webSetupHidden) return;
  uint8_t bars = st == WS_WAIT ? (now / 400) % 4 : 3;
  uint8_t key = st * 4 + bars;
  if (key == lastKey && now - lastAt < 1000) return; // redraw only when something changes
  lastKey = key; lastAt = now;
  if (st == WS_WAIT)
    webDrawSetup(bars, webFailedSsid.length() ? WM_FLAT : WM_SMILE, "Join WiFi", WEB_AP_SSID, "then open", "192.168.4.1",
                 webFailedSsid.length() ? "Can't find \"" + webShort(webFailedSsid, 20) + "\" - set it up again" : String("Press the button to hide this"));
  else if (st == WS_PHONE)
    webDrawSetup(3, WM_GRIN, "Hi phone!", "Pick", "your WiFi", "& password", "The page opens by itself, or go to 192.168.4.1");
  else
    webDrawSetup(3, WM_GRIN, "Saved!", "Bye!", "restarting", "", "");
}

static uint8_t webAudioBuf[4096]; // one voice chunk (the page sends 4 KB = 0.25 s at a time)
static size_t webAudioLen = 0, webAudioHdr = 0;
static uint32_t webAudioId = 0;
static bool webAudioEnd = false;

static void webRoutes()
{
  web.on("/", []() { web.send_P(200, "text/html", WEB_PAGE); });
  web.on("/apple-touch-icon.png", []() {
    web.sendHeader("Cache-Control", "max-age=86400");
    web.send_P(200, "image/png", (const char *)WEB_ICON_PNG, sizeof(WEB_ICON_PNG));
  });
  web.on("/favicon.ico", []() { web.send(204); });
  web.on("/api/state", webSendState);
  web.on("/api/face", []() {
    int i = web.arg("i").toInt();
    if (!duelActive()) bathHide(); // picking a face ends Finn's Bath Time
    if (i == EXPR_ASLEEP && !duelActive()) bmoSleepNow();
    else if (i >= 0 && i < EXPR_COUNT && !duelActive()) { bmoWake(); faceShow((FaceExpr)i); }
    webSendState();
  });
  // a = id of a voice clip that will stream to /api/audio (0 or missing: no sound on BMO)
  web.on("/api/say", []() {
    if (!duelActive())
    {
      bmoWake();
      uint32_t a = strtoul(web.arg("a").c_str(), nullptr, 10);
      if (a) audioStart(a);
      camScreenNoteLine(web.arg("t").c_str()); // "BMO is camera" brings up the camera as the line starts
      talkStart(web.arg("t").c_str(), web.arg("ms").toInt(), a != 0);
    }
    webSendState();
  });
  // One chunk of the voice. Raw body: 4-byte clip id (little-endian), 1 flag byte (1 = last chunk),
  // then 16 kHz 8-bit mu-law samples. (The id travels in the body because this server doesn't read the
  // URL's ?query for raw uploads.) Replies how many samples fit ("took", -1 = that clip was stopped)
  // and the room left.
  web.on("/api/audio", HTTP_POST, []() {
    webLastUse = millis();
    long took = -1;
    if (webAudioId && webAudioId == audioId())
    {
      took = audioPush(webAudioBuf, webAudioLen);
      if (webAudioEnd && took == (long)webAudioLen) audioEnd();
    }
    web.send(200, "application/json", "{\"took\":" + String(took) + ",\"free\":" + String(audioFree()) + "}");
  }, []() {
    HTTPRaw &r = web.raw(); // hold the chunk until the handler above
    if (r.status == RAW_START) { webAudioLen = 0; webAudioHdr = 0; webAudioId = 0; webAudioEnd = false; }
    else if (r.status == RAW_WRITE)
    {
      const uint8_t *p = r.buf;
      size_t n = r.currentSize;
      while (n && webAudioHdr < 5) // header bytes may in theory be split across reads
      {
        if (webAudioHdr < 4) webAudioId |= (uint32_t)*p << (8 * webAudioHdr);
        else webAudioEnd = *p & 1;
        webAudioHdr++; p++; n--;
      }
      n = min(n, sizeof(webAudioBuf) - webAudioLen);
      memcpy(webAudioBuf + webAudioLen, p, n);
      webAudioLen += n;
    }
  });
  // Volume slider: v = 0..100, saved; shows the volume screen on BMO.
  // Plays a short beep at the new level when the slider is let go (q=1: still dragging, no beep)
  web.on("/api/volume", []() {
    bool dragging = web.arg("q") == "1";
    audioSetVolume(web.arg("v").toInt(), !dragging); // saved once, when the slider is let go
    if (!duelActive()) volScreenShow();
    if (!duelActive() && !talkActive() && !dragging) audioBeep(880, 150);
    webSendState();
  });
  // External LED dimmer: v = 0..100, saved
  web.on("/api/led", []() { ledSetBrightness(web.arg("v").toInt()); webSendState(); });
  // Flash the external LED in any colour for 5 s: c = RRGGBB (hex). Not during a duel, which uses the LED itself
  web.on("/api/flash", []() {
    if (web.arg("c").length() == 6 && !duelActive()) ledFlash(strtoul(web.arg("c").c_str(), nullptr, 16));
    webSendState();
  });
  // Finn's Bath Time screen: on, or off again if it's already up
  web.on("/api/bath", []() { if (!duelActive()) { if (bathActive()) bathHide(); else { bmoWake(); bathShow(); } } webSendState(); });
  web.on("/api/beep", []() { if (!duelActive()) { talkStop(); audioBeep(880, 300); } webSendState(); });
  web.on("/api/stop", []() { talkStop(); webSendState(); });
  web.on("/api/poke", []() { bmoPoke(); webSendState(); });
  web.on("/api/duel", []() { if (!duelActive()) { bmoWake(); talkStop(); beginDuel(false); } webSendState(); });
  // Sleep button: on=1 sleep now, on=0 wake up (at bedtime: for BMO_WAKE_MS)
  web.on("/api/sleep", []() { if (!duelActive()) { if (web.arg("on") == "1") bmoSleepNow(); else bmoWake(); } webSendState(); });
  web.on("/api/theme", []() { if (!duelActive()) faceSetTheme(faceThemeIndex() + 1); webSendState(); });
  // Settings sheet: nearby networks as JSON, strongest first, one entry per name
  web.on("/api/scan", []() {
    if (!webApMode && WiFi.getMode() != WIFI_AP_STA) WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    String j = "[", seen = "\n";
    for (int i = 0; i < n; i++)
    {
      String s = WiFi.SSID(i);
      if (!s.length() || seen.indexOf("\n" + s + "\n") >= 0) continue;
      seen += s + "\n";
      if (j.length() > 1) j += ",";
      j += "{\"s\":\"" + webJsonEsc(s) + "\",\"r\":" + String(WiFi.RSSI(i)) + ",\"l\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "0" : "1") + "}";
    }
    WiFi.scanDelete();
    web.send(200, "application/json", j + "]");
  });
  web.on("/wifi", HTTP_GET, []() {
    if (web.hasArg("scan")) webScan();
    String page = FPSTR(WEB_WIFI_PAGE);
    if (web.hasArg("err"))
      page += "<p style=\"background:#ffe1e1;color:#b33;border-radius:12px;padding:10px 12px;margin:0 0 8px\">&#x26A0;&#xFE0F; Enter the WiFi password (at least 8 characters). BMO won't save a WiFi without one.</p>";
    page += webScanOpts;
    page += FPSTR(WEB_WIFI_PAGE2);
    web.send(200, "text/html", page);
  });
  web.on("/wifi", HTTP_POST, []() {
    Preferences p;
    p.begin("bmo", false);
    if (web.hasArg("forget")) { p.remove("ssid"); p.remove("pass"); }
    else
    {
      String ssid = web.arg("s2"); ssid.trim();     // typed name ("not listed") wins over the picked one
      if (!ssid.length()) ssid = web.arg("s");
      // A WiFi is only saved with its password (WPA passwords are 8+ characters)
      if (!ssid.length() || web.arg("p").length() < 8)
      {
        p.end();
        web.sendHeader("Location", "/wifi?err=1");
        web.send(302, "text/plain", "WiFi name and password (8+ characters) needed");
        return;
      }
      p.putString("ssid", ssid); p.putString("pass", web.arg("p"));
    }
    p.end();
    webSetup = WS_SAVED; webSetupHidden = false; webSetupFrame(millis());
    web.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='font:18px -apple-system;padding:20px;background:#d7ffdc'>Saved. Restarting... then open <b>http://bmo.local</b> on your home WiFi.");
    delay(800);
    ESP.restart();
  });
  web.onNotFound([]() {
    if (webApMode) { web.sendHeader("Location", "http://192.168.4.1/wifi"); web.send(302, "text/plain", ""); } // captive portal: open the setup page
    else web.send(404, "text/plain", "not found");
  });
}

void webBegin()
{
  Preferences p;
  p.begin("bmo", true);
  String ssid = p.getString("ssid", ""), pass = p.getString("pass", "");
  p.end();
  webHaveSaved = ssid.length() > 0;

  if (ssid.length())
  {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(WEB_HOST);
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t t = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t < 12000) { webDrawConnecting(ssid, millis()); delay(100); }
    if (WiFi.status() != WL_CONNECTED) webFailedSsid = ssid;
  }
  if (WiFi.status() == WL_CONNECTED)
  {
    webApMode = false;
    MDNS.begin(WEB_HOST);
    MDNS.addService("http", "tcp", 80);
    Serial.printf("WiFi: %s  http://%s.local\n", WiFi.localIP().toString().c_str(), WEB_HOST);
    webDrawSetup(3, WM_GRIN, "Connected!", WEB_HOST ".local", WiFi.localIP().toString().c_str(), "", "On " + webShort(WiFi.SSID(), 30));
    delay(2500);
  }
  else
  {
    webApMode = true;
    WiFi.disconnect();
    WiFi.mode(WIFI_AP_STA); // AP for the phone + station so the setup page can scan for networks
    webScan();
    WiFi.softAP(WEB_AP_SSID);
    webDns.start(53, "*", WiFi.softAPIP());
    Serial.printf("WiFi hotspot %s  http://192.168.4.1\n", WEB_AP_SSID);
    webSetupFrame(millis());
  }
  webRoutes();
  web.begin();
  if (!webApMode) { g->fillScreen(faceBackground()); g->flush(); }
}

void webLoop()
{
  if (webApMode)
  {
    webDns.processNextRequest();
    // The saved WiFi was out of reach at boot (router off, power cut...): try it again now and then
    static uint32_t idleSince = millis();
    if (WiFi.softAPgetStationNum()) idleSince = millis();
    else if (webHaveSaved && millis() - idleSince > WEB_AP_RETRY_MS) { Serial.println("Retrying saved WiFi"); ESP.restart(); }
  }
  web.handleClient();
}
