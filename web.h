// web.h - WiFi + a phone-friendly control page.
//
// First boot (no WiFi saved): the board makes its own network "BMO". Join it
// on the phone; the setup page pops up (or open http://192.168.4.1) and lets you
// save your home WiFi. After that it joins your WiFi and is at http://bmo.local
// (the IP is also shown on screen at boot). The controls work in both modes.
//
// Include after faceShow/facePoke, talk.h, beginDuel() and the canvas `g`.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <Preferences.h>
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASS ""
#endif

#define WEB_HOST    "bmo"
#define WEB_AP_SSID "BMO"

static WebServer web(80);
static DNSServer webDns;
static bool webApMode = false;
// Last time the phone page talked to us (it polls every 1.5 s while open)
static uint32_t webLastUse = 0;
#define WEB_IN_USE_MS 20000
// Signed: a request handled after `now` was read must still count as in use (not wrap to 'long ago')
bool webInUse(uint32_t now) { return webLastUse && (int32_t)(now - webLastUse) < WEB_IN_USE_MS; }

static const char *const EXPR_NAMES[EXPR_COUNT] = {
  "Neutral", "Smile", "Happy", "Content", "Surprised", "Smirk", "Sad", "Sleepy", "Wink", "Love",
  "Laugh", "Dizzy", "Meh", "Angry", "Shocked", "Whistle", "Skeptical", "Cry", "Nervous", "Excited",
  "Silly", "Delight", "Grin", "Cheer", "Scared", "Asleep"};

#include "web_page.h" // WEB_PAGE + WEB_ICON_PNG

static const char WEB_WIFI_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>BMO WiFi</title>
<style>body{margin:0;padding:20px;font:16px -apple-system,system-ui,sans-serif;background:#d7ffdc;color:#0e1a18}
input,button{display:block;width:100%;font:inherit;padding:12px;margin:8px 0;border:0;border-radius:12px;box-shadow:inset 0 1px 3px #0002}
button{background:#28705a;color:#fff;box-shadow:none;font-weight:600}a{color:#28705a}</style></head><body>
<h2>WiFi setup</h2>
<p>Join BMO to your home WiFi (2.4 GHz). It will restart and then be at <b>http://bmo.local</b>.</p>
<form method="POST" action="/wifi">
<input name="s" placeholder="WiFi name" autocapitalize="none" autocorrect="off" required>
<input name="p" type="password" placeholder="Password">
<button>Save and restart</button></form>
<form method="POST" action="/wifi"><input type="hidden" name="forget" value="1"><button style="background:#a33">Forget WiFi (use BMO hotspot)</button></form>
<p><a href="/">Back to controls</a></p></body></html>)HTML";

static void webSendState()
{
  webLastUse = millis();
  String net = webApMode ? String("Hotspot " WEB_AP_SSID " (192.168.4.1)")
                         : WiFi.SSID() + " - " + WiFi.localIP().toString() + " / " WEB_HOST ".local";
  String text = talkCurrent();
  text.replace("\\", "\\\\"); text.replace("\"", "\\\"");
  String j = "{\"expr\":" + String((int)faceExpression()) + ",\"talking\":" + (talkActive() ? "true" : "false") +
             ",\"duel\":" + (duelActive() ? "true" : "false") + ",\"asleep\":" + (bmoIsAsleep() ? "true" : "false") + ",\"vol\":" + String(audioVolume()) + ",\"led\":" + String(ledBrightness()) + ",\"sound\":" + (audioBusy() ? "true" : "false") + ",\"lvl\":" + String(audioLvl) + ",\"text\":\"" + text + "\",\"net\":\"" + net + "\"}";
  web.send(200, "application/json", j);
}

// Big two-line message on the screen (boot / WiFi status).
static void webScreenMsg(const String &a, const String &b, uint16_t col = 0)
{
  g->fillScreen(faceBackground());
  g->setTextColor(col ? col : faceTheme().ink);
  g->setTextSize(2);
  g->setCursor((FACE_SCREEN_W - a.length() * 12) / 2, 62); g->print(a);
  g->setCursor((FACE_SCREEN_W - b.length() * 12) / 2, 92); g->print(b);
  g->flush();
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
  // Volume slider: v = 0..100, saved; plays a short beep at the new level
  web.on("/api/volume", []() {
    audioSetVolume(web.arg("v").toInt());
    if (!duelActive() && !talkActive()) audioBeep(880, 150);
    webSendState();
  });
  // External LED dimmer: v = 0..100, saved
  web.on("/api/led", []() { ledSetBrightness(web.arg("v").toInt()); webSendState(); });
  web.on("/api/beep", []() { if (!duelActive()) { talkStop(); audioBeep(880, 300); } webSendState(); });
  web.on("/api/stop", []() { talkStop(); webSendState(); });
  web.on("/api/poke", []() { bmoPoke(); webSendState(); });
  web.on("/api/duel", []() { if (!duelActive()) { bmoWake(); talkStop(); beginDuel(false); } webSendState(); });
  // Sleep button: on=1 sleep now, on=0 wake up (at bedtime: for BMO_WAKE_MS)
  web.on("/api/sleep", []() { if (!duelActive()) { if (web.arg("on") == "1") bmoSleepNow(); else bmoWake(); } webSendState(); });
  web.on("/api/theme", []() { if (!duelActive()) faceSetTheme(faceThemeIndex() + 1); webSendState(); });
  web.on("/wifi", HTTP_GET, []() { web.send(200, "text/html", FPSTR(WEB_WIFI_PAGE)); });
  web.on("/wifi", HTTP_POST, []() {
    Preferences p;
    p.begin("bmo", false);
    if (web.hasArg("forget")) { p.remove("ssid"); p.remove("pass"); }
    else { p.putString("ssid", web.arg("s")); p.putString("pass", web.arg("p")); }
    p.end();
    web.send(200, "text/html", "<meta name=viewport content='width=device-width'><body style='font:18px -apple-system;padding:20px;background:#d7ffdc'>Saved. Restarting... then open <b>http://bmo.local</b> on your home WiFi.");
    delay(800);
    ESP.restart();
  });
  web.onNotFound([]() {
    if (webApMode) { web.sendHeader("Location", "http://192.168.4.1/"); web.send(302, "text/plain", ""); } // captive portal
    else web.send(404, "text/plain", "not found");
  });
}

void webBegin()
{
  Preferences p;
  p.begin("bmo", true);
  String ssid = p.getString("ssid", ""), pass = p.getString("pass", "");
  p.end();
  // Nothing saved from the web page: use the WiFi built in from secrets.h
  if (!ssid.length() && strcmp(WIFI_SSID, "YOUR_WIFI_NAME") != 0) { ssid = WIFI_SSID; pass = WIFI_PASS; }

  if (ssid.length())
  {
    webScreenMsg("Connecting to WiFi", ssid);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(WEB_HOST);
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t t = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t < 12000) delay(100);
  }
  if (WiFi.status() == WL_CONNECTED)
  {
    webApMode = false;
    MDNS.begin(WEB_HOST);
    MDNS.addService("http", "tcp", 80);
    Serial.printf("WiFi: %s  http://%s.local\n", WiFi.localIP().toString().c_str(), WEB_HOST);
    webScreenMsg(WEB_HOST ".local", WiFi.localIP().toString());
    delay(2500);
  }
  else
  {
    webApMode = true;
    WiFi.mode(WIFI_AP);
    WiFi.softAP(WEB_AP_SSID);
    webDns.start(53, "*", WiFi.softAPIP());
    Serial.printf("WiFi hotspot %s  http://192.168.4.1\n", WEB_AP_SSID);
    webScreenMsg("Join WiFi: " WEB_AP_SSID, "open 192.168.4.1");
    delay(3500);
  }
  webRoutes();
  web.begin();
  g->fillScreen(faceBackground());
  g->flush();
}

void webLoop()
{
  if (webApMode) webDns.processNextRequest();
  web.handleClient();
}
