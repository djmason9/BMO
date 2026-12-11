// BMO — a little animated robot face for the Waveshare ESP32-C6-LCD-1.47 (ST7789 172x320, WS2812 on GPIO8).
// External mood LED (WS2812B/SK6812): DIN on GPIO18, 5V and GND; it shows the same mood colour as GPIO8.
// Face ported from the Micro-Macintosh project (face.h).
//
// Every few minutes it plays a Quick Draw duel (duel.h) before going back to the face.
//
// BOOT button (GPIO9):  short press  = poke it (random reaction)
//                       double press = start a Quick Draw duel and play it yourself
//                       long press   = cycle backlight brightness (in a duel: quit the duel)
//                       in a duel: press at DRAW! to shoot (any press takes over the left gunslinger)
// Serial (115200):      'g' start a duel (cpu vs cpu), 'G' start a duel as player,
//                       'n' next expression, '0'..'9' then 'A'..'P' (no G) pick expression by index,
//                       't' switch colour theme (mint / glow),
//                       's' dump frame as raw RGB565 after a "FRAME" marker
#include <Arduino_GFX_Library.h>
#include "face.h"

#define PIN_MOSI 6
#define PIN_SCLK 7
#define PIN_CS   14
#define PIN_DC   15
#define PIN_RST  21
#define PIN_BL   22
#define PIN_LED  8   // on-board WS2812 (R,G,B byte order)
#define PIN_MOOD 18  // external WS2812B/SK6812 mood LED (G,R,B byte order)
#define MOOD_GAIN 3  // external LED brightness vs the on-board one (it sits behind/outside the case)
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
static void ledWrite(uint8_t r, uint8_t gg, uint8_t b)
{
  rgbLedWriteOrdered(PIN_LED, LED_COLOR_ORDER_RGB, r, gg, b);
  rgbLedWriteOrdered(PIN_MOOD, LED_COLOR_ORDER_GRB, moodGain(r), moodGain(gg), moodGain(b));
}

// Serial keys that pick an expression by index (skips the command letters g G n s t)
static const char EXPR_KEYS[] = "0123456789ABCDEFHIJKLMNOP";

#include "duel.h" // Quick Draw mini-game (uses g and ledWrite)

// Old Apple laptop sleep light: soft white "breathing", about 12 breaths a minute.
// Quick-ish rise, slower fade, then a short rest fully off. Squared for a gamma-like curve.
static float applePulse(uint32_t now)
{
  float p = (now % 5000) / 5000.0f, b;
  if (p < 0.4f)      { b = sinf(p / 0.4f * (PI / 2)); }          // inhale
  else if (p < 0.9f) { b = cosf((p - 0.4f) / 0.5f * (PI / 2)); } // exhale
  else               { b = 0.0f; }                               // rest
  b *= b;
  return b * b;
}

// LED colour that follows the mood (both LEDs). Kept fairly dim, except bright red when angry.
static void moodLed(uint32_t now)
{
  uint8_t r = 0, gg = 0, b = 0;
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
    float k = applePulse(now);
    r = 42 * k; gg = 40 * k; b = 34 * k; // warm white
    break;
  }
  }
  // LED writes are slow (~ms each): only send changes, at most every 50 ms
  static uint32_t last = 0xFFFFFFFF, lastAt = 0;
  uint32_t packed = (r << 16) | (gg << 8) | b;
  if (packed != last && now - lastAt >= 50)
  {
    lastAt = now;
    ledWrite(r, gg, b);
    last = packed;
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

#include "talk.h" // "say" text: lip-sync + captions
static void beginDuel(bool human);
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
  ledWrite(80, 0, 0); delay(300);
  ledWrite(0, 80, 0); delay(300);
  ledWrite(0, 0, 80); delay(300);
  ledWrite(0, 0, 0);
  webBegin();
  faceBegin();
  g->setTextWrap(false);
  attachInterrupt(digitalPinToInterrupt(PIN_BOOT), duelIsr, FALLING);
  Serial.printf("BMO running. free heap %u\n", ESP.getFreeHeap());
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
    if (clicks >= 2) beginDuel(true);
    else facePoke();
    clicks = 0;
  }

  // ---- Quick Draw duel ----
  if (!duelActive())
  {
    duelPressFlag = false; // presses only count as shots inside a duel
    bool busy = talkActive() || webInUse(frameStart); // talking, or someone using the phone page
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

  // ---- Face ----
  uint32_t t0 = micros();
  talkUpdate(frameStart);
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
    else if (c == 'G') beginDuel(true);
    else if (c == 'n') facePoke();
    else if (c == 'T') talkStart("Hi friend! Who wants to play video games? I love you!");
    else if (c == 'W') { Serial.println(webApMode ? "hotspot BMO 192.168.4.1" : WiFi.localIP().toString().c_str()); }
    else if (c == 't') faceSetTheme(faceThemeIndex() + 1);
    else if (c == 's') { Serial.print("FRAME"); Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2); Serial.flush(); }
    else if (const char *k = strchr(EXPR_KEYS, c)) { if (c && k - EXPR_KEYS < EXPR_COUNT) faceShow((FaceExpr)(k - EXPR_KEYS)); }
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
