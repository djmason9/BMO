// BMO — a little animated robot face for the Waveshare ESP32-C6-LCD-1.47 (ST7789 172x320, WS2812 on GPIO8).
// External mood LED (WS2812B/SK6812): DIN on GPIO18, 5V and GND; it shows the same mood colour as GPIO8.
// Speaker: MAX98357A I2S amp on GPIO19 (BCLK), GPIO20 (LRC), GPIO23 (DIN) - see audio.h.
// Face ported from the Micro-Macintosh project (face.h).
//
// Every few minutes it plays a Quick Draw duel (duel.h) before going back to the face.
//
// BOOT button (GPIO9):  short press  = poke it (giggle, then laugh)
//                       double press = start a Quick Draw duel and play it yourself
//                       long press   = cycle backlight brightness (in a duel: quit the duel)
//                       in a duel: press at DRAW! to shoot (any press takes over the left gunslinger)
// Serial (115200):      'g' start a duel (cpu vs cpu), 'G' start a duel as player,
//                       'n' poke (giggle + laugh), '0'..'9' then 'A'..'R' (no G) pick expression by index (R = D:),
//                       't' switch colour theme (mint / glow), 'b' test beep on the speaker,
//                       'Q' go to sleep (any face key wakes it), 'W' WiFi address + time,
//                       's' dump frame as raw RGB565 after a "FRAME" marker
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include "face.h"

#define PIN_MOSI 6
#define PIN_SCLK 7
#define PIN_CS   14
#define PIN_DC   15
#define PIN_RST  21
#define PIN_BL   22
#define PIN_LED  8   // on-board WS2812 (R,G,B byte order)
#define ONBOARD_LED 0 // 1 = the on-board LED shows the mood too; 0 = kept off (only the external LED lights)
#define PIN_MOOD 18  // external WS2812B/SK6812 mood LED (G,R,B byte order)
#define MOOD_GAIN 3  // external LED brightness vs the on-board one (it sits behind/outside the case)
#define BREATH_MAX 128 // neutral-face breathing light: brightness at the top of a breath (128 = 50%), both LEDs
#define BREATH_MIN 0.06f // bottom of a breath, as a share of BREATH_MAX: it never fades out
#define LED_DIM_MIN 5   // lowest setting of the external LED dimmer (%): it never goes out
#define FLASH_MS 5000      // colour flash from the phone page: how long it lasts
#define FLASH_HALF_MS 250  // ... and how long each on / off part is (250 = 2 flashes a second)
#define PIN_BOOT 9
#define PIN_SDCS 4

Arduino_DataBus *bus = new Arduino_HWSPI(PIN_DC, PIN_CS, PIN_SCLK, PIN_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *panel = new Arduino_ST7789(bus, PIN_RST, 3 /*landscape, flipped 180*/, true /*IPS*/, 172, 320, 34, 0, 34, 0);
Arduino_Canvas *g = new Arduino_Canvas(FACE_SCREEN_W, FACE_SCREEN_H, panel);

// Backlight levels (10-bit PWM). Waveshare recommends <=50% to avoid burn-in.
static const uint16_t BL_LEVELS[] = {512, 256, 96};
static uint8_t blLevel = 0;

// This board's WS2812 takes bytes in R,G,B order (the core's default is G,R,B,
// which shows red as green), so always write through this.
// The external mood LED gets the same colour, brighter (standard WS2812B/SK6812 use G,R,B).
static inline uint8_t moodGain(uint8_t v) { return v * MOOD_GAIN > 255 ? 255 : v * MOOD_GAIN; }
// External LED dimmer from the phone page: 0..100 %, saved (Preferences "bmo"/"led").
// Only scales the external LED (GPIO18); the on-board one is unchanged.
static uint8_t moodBrightPct = 100;
static uint32_t moodLedLast = 0xFFFFFFFF; // last colour sent by moodLed (reset to force a resend)
// A colour that is on stays at least 1 after dimming, so the dimmer never turns the LED off
static inline uint8_t moodDim(uint16_t v)
{
  if (!v) return 0;
  v = v * moodBrightPct / 100;
  return v > 255 ? 255 : v < 1 ? 1 : v;
}
// gain = false: the external LED gets the same values as the on-board one (no MOOD_GAIN boost)
static void ledWrite(uint8_t r, uint8_t gg, uint8_t b, bool gain = true)
{
#if ONBOARD_LED
  rgbLedWriteOrdered(PIN_LED, LED_COLOR_ORDER_RGB, r, gg, b);
#endif
  if (gain) rgbLedWriteOrdered(PIN_MOOD, LED_COLOR_ORDER_GRB, moodDim(moodGain(r)), moodDim(moodGain(gg)), moodDim(moodGain(b)));
  else rgbLedWriteOrdered(PIN_MOOD, LED_COLOR_ORDER_GRB, moodDim(r), moodDim(gg), moodDim(b));
}
int ledBrightness() { return moodBrightPct; }
void ledSetBrightness(int pct)
{
  pct = pct < LED_DIM_MIN ? LED_DIM_MIN : pct > 100 ? 100 : pct;
  if (pct == moodBrightPct) return;
  moodBrightPct = pct;
  moodLedLast = 0xFFFFFFFF; // resend the current colour at the new level
  Preferences p;
  p.begin("bmo", false);
  p.putUChar("led", pct);
  p.end();
}
// Colour flash from the phone page: blinks any colour for FLASH_MS, then moodLed goes back to the mood.
static bool flashOn = false;
static uint32_t flashUntil = 0;
static uint8_t flashR = 0, flashG = 0, flashB = 0;
void ledFlash(uint32_t rgb) // 0xRRGGBB, as picked on a screen
{
  // Screen colours are gamma-coded and the LED is linear: square them so e.g. orange doesn't look yellow
  auto lin = [](uint8_t v) -> uint8_t { return (v * v + 254) / 255; };
  flashR = lin(rgb >> 16); flashG = lin(rgb >> 8); flashB = lin(rgb);
  flashUntil = millis() + FLASH_MS;
  flashOn = true;
}
static void ledLoadBrightness()
{
  Preferences p;
  p.begin("bmo", true);
  moodBrightPct = p.getUChar("led", 100);
  p.end();
  if (moodBrightPct > 100) moodBrightPct = 100;
  if (moodBrightPct < LED_DIM_MIN) moodBrightPct = LED_DIM_MIN;
}

// Serial keys that pick an expression by index (skips the command letters g G n s t)
static const char EXPR_KEYS[] = "0123456789ABCDEFHIJKLMNOPQR"; // Q = asleep (goes to sleep), R = D: (horror)

#include "duel.h" // Quick Draw mini-game (uses g and ledWrite)

// Old Apple laptop sleep light: soft white "breathing", about 12 breaths a minute.
// Quick-ish rise, slower fade, then a short rest at the bottom (BREATH_MIN, never off). Squared once for a gamma-like curve
// (it used to be squared twice, which left it near-dark for most of each breath).
static float applePulse(uint32_t now)
{
  float p = (now % 5000) / 5000.0f, b;
  if (p < 0.4f)      { b = sinf(p / 0.4f * (PI / 2)); }          // inhale
  else if (p < 0.9f) { b = cosf((p - 0.4f) / 0.5f * (PI / 2)); } // exhale
  else               { b = 0.0f; }                               // rest
  return b * b;
}

// LED colour that follows the mood (both LEDs). Kept fairly dim, except bright red when angry.
static void moodLed(uint32_t now)
{
  uint8_t r = 0, gg = 0, b = 0;
  bool gain = true;
  float wave = 0.5f + 0.5f * sinf(now / 400.0f); // slow breathe for calm faces
  switch (faceExpression())
  {
  case EXPR_SMILE:     r = 30; gg = 26; b = 0;  break; // warm yellow
  case EXPR_CONTENT:   r = 8;  gg = 34; b = 6;  break; // soft green
  case EXPR_HAPPY:
  case EXPR_DELIGHT:
  case EXPR_CHEER:
  case EXPR_LAUGH:     r = 40; gg = 18; b = 0;  break; // orange
  case EXPR_GRIN:      r = 22; gg = 36; b = 0;  break; // yellow-green
  case EXPR_SILLY:     r = 16; gg = 40; b = 0;  break; // lime
  case EXPR_SMIRK:     r = 24; gg = 0;  b = 30; break; // purple
  case EXPR_WINK:      r = 40; gg = 10; b = 22; break; // pink
  case EXPR_LOVE:      r = 40; gg = 0;  b = 18; break; // rose
  case EXPR_WHISTLE:   r = 0;  gg = 28; b = 32; break; // cyan
  case EXPR_SKEPTICAL: r = 30; gg = 14; b = 0;  break; // amber
  case EXPR_MEH:       r = 10; gg = 10; b = 12; break; // grey
  case EXPR_SLEEPY:    r = 4 + 4 * wave; gg = 0; b = 8 + 6 * wave; break; // dim violet, breathing
  case EXPR_SAD:
  case EXPR_CRY:       r = 0;  gg = 6;  b = 40; break; // blue
  case EXPR_EXCITED:   r = 40; gg = 30; b = 0;  break; // gold
  case EXPR_SHOCKED:
  case EXPR_SURPRISED: r = 30; gg = 30; b = 30; break; // white
  case EXPR_NERVOUS:
  case EXPR_HORROR:    // D:
  case EXPR_SCARED:    // pale violet that flickers
    r = 18; gg = 14; b = 34;
    if ((now / 60) % 3 == 0) { r /= 3; gg /= 3; b /= 3; }
    break;
  case EXPR_ANGRY: // mad: bright red, throbbing like a temper
  {
    float k = 0.5f + 0.5f * sinf(now / 90.0f);
    r = 120 + (uint8_t)(135 * k); gg = 0; b = 0;
    break;
  }
  case EXPR_DIZZY:
  {
    uint8_t ph = now / 8; // cycle the hue
    r = (ph < 85) ? 40 - ph * 40 / 85 : (ph < 170 ? 0 : (ph - 170) * 40 / 85);
    gg = (ph < 85) ? ph * 40 / 85 : (ph < 170 ? 40 - (ph - 85) * 40 / 85 : 0);
    b = (ph < 85) ? 0 : (ph < 170 ? (ph - 85) * 40 / 85 : 40 - (ph - 170) * 40 / 85);
    break;
  }
  default: // resting face and anything without its own colour: Apple sleep pulse
  {
    float k = BREATH_MIN + (1.0f - BREATH_MIN) * applePulse(now); // never fully dark
    // warm white; the top of each breath is 50% brightness (128 of 255) on both LEDs
    r = BREATH_MAX * k; gg = BREATH_MAX * 0.95f * k; b = BREATH_MAX * 0.8f * k;
    gain = false;
    break;
  }
  }
  if (flashOn) // a colour flash from the phone page covers the mood colour
  {
    int32_t left = (int32_t)(flashUntil - now);
    if (left <= 0) flashOn = false;
    else
    {
      bool lit = ((FLASH_MS - left) / FLASH_HALF_MS) % 2 == 0; // starts lit
      r = lit ? flashR : 0; gg = lit ? flashG : 0; b = lit ? flashB : 0;
      gain = false; // the picked colour as it is
    }
  }
  // LED writes are slow (~ms each): only send changes, at most every 50 ms
  static uint32_t lastAt = 0;
  uint32_t packed = (r << 16) | (gg << 8) | b | (gain ? 0 : 1u << 24);
  if (packed != moodLedLast && now - lastAt >= 50)
  {
    lastAt = now;
    ledWrite(r, gg, b, gain);
    moodLedLast = packed;
  }
}

// Push only a changed rectangle to the panel (a full-screen flush costs ~30ms over SPI).
static void flushRect(const FaceRect &r)
{
  // Small staging buffer, sent in strips (a full-screen one no longer fits once WiFi takes its RAM)
  static uint16_t tmp[8192];
  int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1;
  if (w <= 0 || h <= 0) return;
  uint16_t *fb = g->getFramebuffer();
  if (w == FACE_SCREEN_W) { panel->draw16bitRGBBitmap(0, r.y0, fb + r.y0 * FACE_SCREEN_W, FACE_SCREEN_W, h); return; } // full-width rows are contiguous
  int strip = sizeof(tmp) / 2 / w;
  for (int y0 = 0; y0 < h; y0 += strip)
  {
    int sh = min(strip, h - y0);
    for (int y = 0; y < sh; y++) memcpy(tmp + y * w, fb + (r.y0 + y0 + y) * FACE_SCREEN_W + r.x0, w * 2);
    panel->draw16bitRGBBitmap(r.x0, r.y0 + y0, tmp, w, sh);
  }
}

#include "audio.h" // speaker (MAX98357A I2S amp)
#include "talk.h" // "say" text: lip-sync + captions
#include "volscreen.h" // volume screen shown when the volume changes
#include "camscreen.h" // "BMO is camera!" camera screen
#include "bathscreen.h" // "Finn's Bath Time" flashing red screen
static void beginDuel(bool human);

// ---- Bedtime: BMO sleeps from 7 pm to 5 am (time from the internet over WiFi) ----
#define BMO_TZ        "MST7"  // POSIX time zone. Arizona = MST all year. Pacific with DST: "PST8PDT,M3.2.0,M11.1.0"
#define SLEEP_START_H 19      // 7 pm
#define SLEEP_END_H   5       // 5 am
#define BMO_WAKE_MS   (5 * 60 * 1000UL) // woken at bedtime (poke, the page): stays awake this long
static bool bmoAsleep = false, bmoSleepManual = false, bmoWasBedtime = false;
static uint32_t bmoWakeUntil = 0;
static const int BL_COUNT = sizeof(BL_LEVELS) / sizeof(BL_LEVELS[0]);

// 1 = bedtime now, 0 = daytime, -1 = time not known yet (no internet)
static int bmoBedtime()
{
  struct tm t;
  if (!getLocalTime(&t, 0)) return -1;
  int h = t.tm_hour;
  return SLEEP_START_H > SLEEP_END_H ? (h >= SLEEP_START_H || h < SLEEP_END_H) : (h >= SLEEP_START_H && h < SLEEP_END_H);
}
bool bmoIsAsleep() { return bmoAsleep; }
static void bmoApplySleep(bool s)
{
  if (s == bmoAsleep) return;
  bmoAsleep = s;
  faceSetAsleep(s);
  ledcWrite(PIN_BL, s ? BL_LEVELS[BL_COUNT - 1] : BL_LEVELS[blLevel]); // dim the screen while asleep
}
// Something wants BMO awake (poke, Say, a face, a duel): at bedtime it stays up for BMO_WAKE_MS.
void bmoWake()
{
  bmoSleepManual = false;
  bmoWakeUntil = (millis() + BMO_WAKE_MS) | 1;
  bmoApplySleep(false);
}
// Sleep now (the page's Sleep button), until woken or the next morning.
void bmoSleepNow()
{
  talkStop();
  bmoSleepManual = true;
  bmoWakeUntil = 0;
  bmoApplySleep(true);
}
static void bmoSleepUpdate(uint32_t now)
{
  static uint32_t lastCheck = 0;
  if (now - lastCheck < 1000) return;
  lastCheck = now;
  bool bedtime = bmoBedtime() == 1;
  if (!bedtime && bmoWasBedtime) bmoSleepManual = false; // morning: up for the day
  bmoWasBedtime = bedtime;
  if (bmoWakeUntil && (int32_t)(now - bmoWakeUntil) >= 0) bmoWakeUntil = 0;
  bool want = bmoSleepManual || (bedtime && !bmoWakeUntil);
  if (want && !bmoAsleep && (duelActive() || talkActive() || audioBusy())) return; // let it finish first
  bmoApplySleep(want);
}

// Poke: BMO giggles (happy ^ ^ face), then laughs (> < face). The mouth opens with each "hee" and "ha".
static uint32_t pokeLaughAt = 0;
static bool pokeSound = false;
static void bmoPoke()
{
  if (duelActive()) return;
  bmoWake();
  talkStop();
  faceShow(EXPR_HAPPY);
  uint32_t giggleMs = audioGiggleLaugh();
  pokeLaughAt = millis() + giggleMs + 100 | 1; // +100: the amp's buffer delay
  pokeSound = true;
}
static void pokeUpdate(uint32_t now)
{
  if (talkActive()) pokeLaughAt = 0; // started talking instead
  if (pokeLaughAt && (int32_t)(now - pokeLaughAt) >= 0) { pokeLaughAt = 0; faceShow(EXPR_LAUGH); }
  if (!pokeSound) return;
  if (audioBusy() && !talkActive()) faceMouthFollow(fminf(1.0f, audioLevel() * 2.0f));
  else { pokeSound = false; faceMouthFollow(-1); }
}

#include "web.h"  // WiFi + phone control page

void setup()
{
  Serial.begin(115200);
  pinMode(PIN_SDCS, OUTPUT); digitalWrite(PIN_SDCS, HIGH); // keep SD off the shared SPI bus
  pinMode(PIN_BOOT, INPUT_PULLUP);
  ledcAttach(PIN_BL, 5000, 10); ledcWrite(PIN_BL, 0);
  if (!g->begin(80000000)) Serial.println("canvas alloc failed");
  g->fillScreen(faceBackground()); g->flush();
  ledcWrite(PIN_BL, BL_LEVELS[blLevel]);
  // Colour check: red, green, blue at boot
  rgbLedWriteOrdered(PIN_LED, LED_COLOR_ORDER_RGB, 0, 0, 0); // on-board LED off (see ONBOARD_LED)
  ledLoadBrightness();
  ledWrite(80, 0, 0); delay(300);
  ledWrite(0, 80, 0); delay(300);
  ledWrite(0, 0, 80); delay(300);
  ledWrite(0, 0, 0);
  audioBegin();
  webBegin();
  if (!webApMode) configTzTime(BMO_TZ, "pool.ntp.org", "time.google.com"); // clock for the bedtime schedule
  faceBegin();
  g->setTextWrap(false);
  attachInterrupt(digitalPinToInterrupt(PIN_BOOT), duelIsr, FALLING);
  Serial.printf("BMO running. free heap %u\n", ESP.getFreeHeap());
  audioBeep(1047, 70); delay(90); audioBeep(1568, 110); // boot chirp: the speaker works
}

static uint32_t nextDuelAt = 0, duelPendingAt = 0;
static void scheduleDuel(uint32_t now) { nextDuelAt = now + random(DUEL_MIN_GAP_S, DUEL_MAX_GAP_S + 1) * 1000UL; }

static void beginDuel(bool human)
{
  talkStop();
  duelPendingAt = 0;
  duelStart(human);
}

static void endDuel(uint32_t now)
{
  duelStop();
  faceSetTheme(faceThemeIndex()); // repaint the whole face screen
  int r = duelResult();
  faceShow(r > 0 ? EXPR_EXCITED : r < 0 ? EXPR_SAD : EXPR_HAPPY);
  scheduleDuel(now);
}

void loop()
{
  uint32_t frameStart = millis();
  if (!nextDuelAt) scheduleDuel(frameStart);
  webLoop();

  // ---- BOOT button ----
  static uint32_t pressT = 0, clickT = 0; static bool down = false, longDone = false; static int clicks = 0;
  bool b = digitalRead(PIN_BOOT) == LOW;
  if (b && !down) { down = true; pressT = frameStart; longDone = false; }
  if (b && down && !longDone && frameStart - pressT > 800)
  {
    longDone = true; clicks = 0;
    if (duelActive()) endDuel(frameStart);
    else
    {
      blLevel = (blLevel + 1) % (sizeof(BL_LEVELS) / sizeof(BL_LEVELS[0]));
      ledcWrite(PIN_BL, BL_LEVELS[blLevel]);
    }
  }
  if (!b && down)
  {
    down = false;
    if (!longDone && frameStart - pressT > 30 && !duelActive()) { clicks++; clickT = frameStart; }
  }
  if (clicks && !down && frameStart - clickT > 300) // click window closed
  {
    if (webSetupActive()) { webSetupHide(); faceSetTheme(faceThemeIndex()); } // any press: hide the WiFi setup screen, back to the face
    else if (camScreenActive()) camScreenHide(); // any press: put the camera away
    else if (bathActive()) bathHide();           // or the bath time screen
    else if (clicks >= 2) { bmoWake(); beginDuel(true); }
    else bmoPoke();
    clicks = 0;
  }

  // ---- WiFi setup screen (hotspot mode) ----
  if (webApMode && !duelActive())
  {
    webSetupFrame(frameStart);
    if (webSetupActive())
    {
      moodLed(frameStart);
      while (Serial.available()) { int c = Serial.read(); if (c == 's') { Serial.print("FRAME"); Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2); Serial.flush(); } }
      uint32_t spent = millis() - frameStart;
      if (spent < 50) delay(50 - spent);
      return;
    }
  }

  // ---- Quick Draw duel ----
  if (!duelActive())
  {
    duelPressFlag = false; // presses only count as shots inside a duel
    bool busy = bmoAsleep || talkActive() || audioBusy() || webInUse(frameStart); // talking, giggling, or someone using the phone page
    if (busy && duelPendingAt) { duelPendingAt = 0; nextDuelAt = frameStart; } // call off a duel that was about to start
    if (busy && (int32_t)(frameStart - nextDuelAt) >= 0)
      nextDuelAt = frameStart + 5000;
    if (!duelPendingAt && (int32_t)(frameStart - nextDuelAt) >= 0)
    {
      faceShow(EXPR_EXCITED); // ooh, game time
      duelPendingAt = frameStart + 1500;
    }
    if (duelPendingAt && (int32_t)(frameStart - duelPendingAt) >= 0) beginDuel(false);
  }
  if (duelActive())
  {
    if (!duelFrame(frameStart)) endDuel(millis());
    while (Serial.available()) { int c = Serial.read(); if (c == 's') { Serial.print("FRAME"); Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2); Serial.flush(); } }
    uint32_t spent = millis() - frameStart;
    if (spent < 33) delay(33 - spent);
    return;
  }

  // ---- Screens that take over from the face, top first: volume (for a moment after the volume
  // changes), camera ("BMO is camera!"), Finn's Bath Time. One underneath redraws itself when it's uncovered.
  bool volUp = volScreenFrame(frameStart);
  if (volUp) { camScreenRedraw(); bathRedraw(); }
  bool camUp = !volUp && camScreenFrame(frameStart);
  if (camUp) bathRedraw();
  if (volUp || camUp || bathFrame(frameStart))
  {
    bmoSleepUpdate(frameStart); // keep talking, pokes and the face's timers going underneath
    talkUpdate(frameStart);
    pokeUpdate(frameStart);
    faceUpdate(frameStart);
    moodLed(frameStart);
    while (Serial.available()) { int c = Serial.read(); if (c == 's') { Serial.print("FRAME"); Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2); Serial.flush(); } }
    uint32_t spent = millis() - frameStart;
    if (spent < FACE_FRAME_MS) delay(FACE_FRAME_MS - spent);
    return;
  }

  // ---- Face ----
  uint32_t t0 = micros();
  bmoSleepUpdate(frameStart);
  talkUpdate(frameStart);
  pokeUpdate(frameStart);
  faceUpdate(frameStart);
  FaceRect rects[FACE_PARTS];
  int nRects = faceRender(g->getFramebuffer(), rects);
  talkPaint(rects, nRects);
  uint32_t t1 = micros();
  for (int i = 0; i < nRects; i++) flushRect(rects[i]);
  uint32_t t2 = micros();
  moodLed(frameStart);

  // ---- Serial debug ----
  while (Serial.available())
  {
    int c = Serial.read();
    if (c == 'g') beginDuel(false);
    else if (c == 'G') { bmoWake(); beginDuel(true); }
    else if (c == 'n') bmoPoke();
    else if (c == 'T') talkStart("Hi friend! Who wants to play video games? I love you!");
    else if (c == 'W')
    {
      Serial.println(webApMode ? "hotspot BMO 192.168.4.1" : WiFi.localIP().toString().c_str());
      struct tm t;
      if (getLocalTime(&t, 0)) Serial.printf("time %02d:%02d, %s\n", t.tm_hour, t.tm_min, bmoAsleep ? "asleep" : "awake");
      else Serial.println("time not known yet");
    }
    else if (c == 't') faceSetTheme(faceThemeIndex() + 1);
    else if (c == 'b') audioBeep(880, 300);
    else if (c == 's') { Serial.print("FRAME"); Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2); Serial.flush(); }
    else if (const char *k = strchr(EXPR_KEYS, c))
    {
      int i = k - EXPR_KEYS;
      if (c && i == EXPR_ASLEEP) bmoSleepNow();
      else if (c && i < EXPR_COUNT) { bmoWake(); faceShow((FaceExpr)i); }
    }
  }

  // ---- Frame pacing + stats ----
  static uint32_t frames = 0, statT = 0, renderUs = 0, flushUs = 0;
  frames++; renderUs += t1 - t0; flushUs += t2 - t1;
  if (frameStart - statT >= 5000)
  {
    Serial.printf("fps=%.1f render=%.1fms (eyes %.1f mouth %.1f glow %.1f upscale %.1f) flush=%.1fms expr=%d heap=%u\n", frames * 1000.0f / (frameStart - statT),
                  renderUs / 1000.0f / frames, faceEyesUs / 1000.0f, faceMouthUs / 1000.0f, faceGlowUs / 1000.0f, faceUpscaleUs / 1000.0f, flushUs / 1000.0f / frames, faceExpression(), ESP.getFreeHeap());
    frames = 0; statT = frameStart; renderUs = flushUs = 0;
  }
  uint32_t spent = millis() - frameStart;
  if (spent < FACE_FRAME_MS) delay(FACE_FRAME_MS - spent);
}
