// BMO-QT — the little BMO face on a LilyGO T-QT Pro (ESP32-S3, GC9107 0.85" 128x128 IPS).
// A smaller version of the main BMO sketch (../BMO.ino): the same faces, bedtime, themes, Quick Draw
// duel, camera and Bath Time screens and phone control page, but no speaker (no voice / Say, no volume,
// no giggles) and no mood LED. The main BMO sources in the folder above are not used or changed.
//
// Buttons (the T-QT Pro has two):
//   left  (GPIO0, BOOT)   short press  = poke it (happy, then a laugh)
//                         double press = start a Quick Draw duel and play it yourself
//                         long press   = backlight brightness (in a duel: quit the duel)
//   right (GPIO47)        short press  = next face           long press = switch colour theme
//   either, in a duel: press at DRAW! to shoot (any press takes over the left gunslinger)
//   either, while the WiFi setup, camera or Bath Time screen is up: put it away
// Serial (115200):      'g' start a duel (cpu vs cpu), 'G' start a duel as player,
//                       'n' poke, '0'..'9' then 'A'..'R' (no G) pick expression by index (R = D:),
//                       't' switch colour theme, 'Q' go to sleep (any face key wakes it),
//                       'W' WiFi address + time, 's' dump frame as raw RGB565 after a "FRAME" marker
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include "face.h"

// T-QT Pro display pins (LilyGO pin_config.h / Arduino_GFX LILYGO_T_QT_PRO)
#define PIN_MOSI 2
#define PIN_SCLK 3
#define PIN_CS   5
#define PIN_DC   6
#define PIN_RST  1
#define PIN_BL   10 // backlight, on when LOW
#define PIN_BTN_L 0  // BOOT
#define PIN_BTN_R 47
#define PANEL_ROTATION 0 // 0..3: turn the picture if the board sits another way round in the case

Arduino_DataBus *bus = new Arduino_ESP32SPI(PIN_DC, PIN_CS, PIN_SCLK, PIN_MOSI, GFX_NOT_DEFINED);
Arduino_GFX *panel = new Arduino_GC9107(bus, PIN_RST, PANEL_ROTATION, true /*IPS*/);
Arduino_Canvas *g = new Arduino_Canvas(FACE_SCREEN_W, FACE_SCREEN_H, panel);

// Backlight levels (10-bit PWM, 1023 = full). The pin is active-low, so blWrite() inverts it.
static const uint16_t BL_LEVELS[] = {800, 360, 110};
static const int BL_COUNT = sizeof(BL_LEVELS) / sizeof(BL_LEVELS[0]);
static uint8_t blLevel = 0;
static void blWrite(uint16_t v) { ledcWrite(PIN_BL, 1023 - v); }

// Serial keys that pick an expression by index (skips the command letters g G n s t)
static const char EXPR_KEYS[] = "0123456789ABCDEFHIJKLMNOPQR"; // Q = asleep (goes to sleep), R = D: (horror)

// Push only a changed rectangle to the panel.
static void flushRect(const FaceRect &r)
{
  static uint16_t tmp[FACE_SCREEN_W * FACE_SCREEN_H];
  int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1;
  if (w <= 0 || h <= 0) return;
  uint16_t *fb = g->getFramebuffer();
  if (w == FACE_SCREEN_W) { panel->draw16bitRGBBitmap(0, r.y0, fb + r.y0 * FACE_SCREEN_W, FACE_SCREEN_W, h); return; } // full-width rows are contiguous
  for (int y = 0; y < h; y++) memcpy(tmp + y * w, fb + (r.y0 + y) * FACE_SCREEN_W + r.x0, w * 2);
  panel->draw16bitRGBBitmap(r.x0, r.y0, tmp, w, h);
}

#include "duel.h"       // Quick Draw mini-game
#include "camscreen.h"  // "BMO is camera!" camera screen
#include "bathscreen.h" // "Finn's Bath Time" flashing red screen
static void beginDuel(bool human);

// ---- Bedtime: BMO sleeps from 7 pm to 5 am (time from the internet over WiFi) ----
#define BMO_TZ        "MST7"  // POSIX time zone. Arizona = MST all year. Pacific with DST: "PST8PDT,M3.2.0,M11.1.0"
#define SLEEP_START_H 19      // 7 pm
#define SLEEP_END_H   5       // 5 am
#define BMO_WAKE_MS   (5 * 60 * 1000UL) // woken at bedtime (poke, the page): stays awake this long
static bool bmoAsleep = false, bmoSleepManual = false, bmoWasBedtime = false;
static uint32_t bmoWakeUntil = 0;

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
  blWrite(s ? BL_LEVELS[BL_COUNT - 1] : BL_LEVELS[blLevel]); // dim the screen while asleep
}
// Something wants BMO awake (poke, a face, the page): at bedtime it stays up for BMO_WAKE_MS.
void bmoWake()
{
  bmoSleepManual = false;
  bmoWakeUntil = (millis() + BMO_WAKE_MS) | 1;
  bmoApplySleep(false);
}
// Sleep now (the page's Sleep button), until woken or the next morning.
void bmoSleepNow()
{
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
  if (want && !bmoAsleep && duelActive()) return; // let it finish first
  bmoApplySleep(want);
}

// Poke: BMO giggles (happy ^ ^ face), then laughs (> < face). No speaker here, so it's just the faces.
#define POKE_LAUGH_MS 1200
static uint32_t pokeLaughAt = 0;
void bmoPoke()
{
  if (duelActive()) return;
  bmoWake();
  faceShow(EXPR_HAPPY);
  pokeLaughAt = (millis() + POKE_LAUGH_MS) | 1;
}
static void pokeUpdate(uint32_t now)
{
  if (pokeLaughAt && (int32_t)(now - pokeLaughAt) >= 0) { pokeLaughAt = 0; faceShow(EXPR_LAUGH); }
}

// Right button: step through the faces (skips asleep, which is the Sleep button's job)
static void bmoNextFace()
{
  bmoWake();
  pokeLaughAt = 0;
  int e = (faceExpression() + 1) % EXPR_COUNT;
  if (e == EXPR_ASLEEP) e = (e + 1) % EXPR_COUNT;
  faceShow((FaceExpr)e);
}

#include "web.h"  // WiFi + phone control page

// One push button: reports a short click or a long hold (once, while still held).
struct Button
{
  uint8_t pin;
  bool down = false, longDone = false;
  uint32_t pressT = 0;
  // returns 1 = short click (on release), 2 = long hold, 0 = nothing
  int poll(uint32_t now)
  {
    bool b = digitalRead(pin) == LOW;
    if (b && !down) { down = true; pressT = now; longDone = false; }
    if (b && down && !longDone && now - pressT > 800) { longDone = true; return 2; }
    if (!b && down)
    {
      down = false;
      if (!longDone && now - pressT > 30) return 1;
    }
    return 0;
  }
};
static Button btnL{PIN_BTN_L}, btnR{PIN_BTN_R};

static void dumpFrame()
{
  Serial.print("FRAME");
  Serial.write((uint8_t *)g->getFramebuffer(), FACE_SCREEN_W * FACE_SCREEN_H * 2);
  Serial.flush();
}

void setup()
{
  Serial.begin(115200);
  pinMode(PIN_BTN_L, INPUT_PULLUP);
  pinMode(PIN_BTN_R, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_BTN_L), duelIsr, FALLING); // exact press times for the duel
  attachInterrupt(digitalPinToInterrupt(PIN_BTN_R), duelIsr, FALLING);
  ledcAttach(PIN_BL, 5000, 10); blWrite(0);
  if (!g->begin(40000000)) Serial.println("canvas alloc failed");
  g->fillScreen(faceBackground()); g->flush();
  blWrite(BL_LEVELS[blLevel]);
  webBegin();
  if (!webApMode) configTzTime(BMO_TZ, "pool.ntp.org", "time.google.com"); // clock for the bedtime schedule
  faceBegin();
  g->setTextWrap(false);
  Serial.printf("BMO-QT running. free heap %u\n", ESP.getFreeHeap());
}

static uint32_t nextDuelAt = 0, duelPendingAt = 0;
static void scheduleDuel(uint32_t now) { nextDuelAt = now + random(DUEL_MIN_GAP_S, DUEL_MAX_GAP_S + 1) * 1000UL; }

static void beginDuel(bool human)
{
  duelPendingAt = 0;
  pokeLaughAt = 0;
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

static void frameWait(uint32_t frameStart, uint32_t ms)
{
  while (Serial.available()) if (Serial.read() == 's') dumpFrame();
  uint32_t spent = millis() - frameStart;
  if (spent < ms) delay(ms - spent);
}

void loop()
{
  uint32_t frameStart = millis();
  if (!nextDuelAt) scheduleDuel(frameStart);
  webLoop();

  // ---- Buttons ----
  static uint32_t clickT = 0; static int clicks = 0;
  int l = btnL.poll(frameStart), r = btnR.poll(frameStart);
  if (duelActive())
  {
    clicks = 0;                                 // presses are shots (duelIsr)
    if (l == 2) endDuel(frameStart);            // hold left: leave the duel
  }
  else
  {
    duelPressFlag = false;                      // presses only count as shots inside a duel
    if (l == 2) { blLevel = (blLevel + 1) % BL_COUNT; if (!bmoAsleep) blWrite(BL_LEVELS[blLevel]); }
    if (r == 2) faceSetTheme(faceThemeIndex() + 1);
    bool screenUp = webSetupActive() || camScreenActive() || bathActive();
    if ((l == 1 || r == 1) && screenUp)
    {
      if (webSetupActive()) { webSetupHide(); faceSetTheme(faceThemeIndex()); } // back to the face
      else if (camScreenActive()) camScreenHide();
      else bathHide();
      clicks = 0;
    }
    else
    {
      if (r == 1) bmoNextFace();
      if (l == 1) { clicks++; clickT = frameStart; }
    }
    if (clicks && !btnL.down && frameStart - clickT > 300) // click window closed
    {
      if (clicks >= 2) { bmoWake(); beginDuel(true); }
      else bmoPoke();
      clicks = 0;
    }
  }

  // ---- WiFi setup screen (hotspot mode) ----
  if (webApMode && !duelActive())
  {
    webSetupFrame(frameStart);
    if (webSetupActive()) { frameWait(frameStart, 50); return; }
  }

  // ---- Quick Draw duel ----
  if (!duelActive())
  {
    bool busy = bmoAsleep || webInUse(frameStart) || camScreenActive() || bathActive(); // or someone using the phone page
    if (busy && duelPendingAt) { duelPendingAt = 0; nextDuelAt = frameStart; } // call off a duel that was about to start
    if (busy && (int32_t)(frameStart - nextDuelAt) >= 0) nextDuelAt = frameStart + 5000;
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
    frameWait(frameStart, 33);
    return;
  }

  // ---- Screens that take over from the face, top first: camera, Finn's Bath Time ----
  bool camUp = camScreenFrame(frameStart);
  if (camUp) bathRedraw();
  if (camUp || bathFrame(frameStart))
  {
    bmoSleepUpdate(frameStart); // keep the face's timers going underneath
    pokeUpdate(frameStart);
    faceUpdate(frameStart);
    frameWait(frameStart, FACE_FRAME_MS);
    return;
  }

  // ---- Face ----
  uint32_t t0 = micros();
  bmoSleepUpdate(frameStart);
  pokeUpdate(frameStart);
  faceUpdate(frameStart);
  FaceRect rects[FACE_PARTS];
  int nRects = faceRender(g->getFramebuffer(), rects);
  uint32_t t1 = micros();
  for (int i = 0; i < nRects; i++) flushRect(rects[i]);
  uint32_t t2 = micros();

  // ---- Serial debug ----
  while (Serial.available())
  {
    int c = Serial.read();
    if (c == 'g') beginDuel(false);
    else if (c == 'G') { bmoWake(); beginDuel(true); }
    else if (c == 'n') bmoPoke();
    else if (c == 'W')
    {
      Serial.println(webApMode ? "hotspot " WEB_AP_SSID " 192.168.4.1" : WiFi.localIP().toString().c_str());
      struct tm t;
      if (getLocalTime(&t, 0)) Serial.printf("time %02d:%02d, %s\n", t.tm_hour, t.tm_min, bmoAsleep ? "asleep" : "awake");
      else Serial.println("time not known yet");
    }
    else if (c == 't') faceSetTheme(faceThemeIndex() + 1);
    else if (c == 's') dumpFrame();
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
    Serial.printf("fps=%.1f render=%.1fms flush=%.1fms expr=%d heap=%u\n", frames * 1000.0f / (frameStart - statT),
                  renderUs / 1000.0f / frames, flushUs / 1000.0f / frames, faceExpression(), ESP.getFreeHeap());
    frames = 0; statT = frameStart; renderUs = flushUs = 0;
  }
  uint32_t spent = millis() - frameStart;
  if (spent < FACE_FRAME_MS) delay(FACE_FRAME_MS - spent);
}
