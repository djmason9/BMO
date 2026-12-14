// camscreen.h - "BMO Is Camera!": as soon as BMO starts saying that line, the screen turns into a camera:
// dark grey with a little black sensor dot and a big lens. The lens iris opens; when BMO has finished
// talking it snaps a photo (closes and reopens with a click), then the face comes back.
// A button press ends it early.
// Drawn at full resolution with soft (anti-aliased) edges.
//
// Include after face.h, the canvas `g`, flushRect(), audio.h and talk.h; before web.h.

#pragma once

#define CAM_SNAP_MIN_MS 1200  // the photo is taken once BMO stops talking, but not before this
#define CAM_AFTER_MS    2000  // stays up this long after the photo
#define CAM_MAX_MS      20000 // gives up after this, whatever happens
#define CAM_BLADES   7    // iris blades

// Layout (screen pixels)
static const float CAM_DOT_X = 72, CAM_DOT_Y = 46, CAM_DOT_R = 9;   // sensor dot
static const float CAM_LX = 190, CAM_LY = 92, CAM_LR = 56;          // lens centre and outer radius
static const float CAM_IR = CAM_LR * 0.78f;                         // inner (iris) radius
static const uint16_t CAM_BG    = FACE_RGB565(108, 108, 110),
                      CAM_INK   = FACE_RGB565(14, 14, 16),
                      CAM_RIM   = FACE_RGB565(84, 84, 90),
                      CAM_IRIS  = FACE_RGB565(58, 56, 96),
                      CAM_IRIS2 = FACE_RGB565(84, 80, 138),
                      CAM_HOLE  = FACE_RGB565(18, 18, 32),
                      CAM_GLINT = FACE_RGB565(170, 156, 255),
                      CAM_GLINT2= FACE_RGB565(128, 116, 226);

static uint32_t camStart = 0;   // 0 = not showing
static uint32_t camSnapAt = 0;  // when the photo was taken (0 = not yet)
static bool camFull = false;    // whole screen drawn since it started
static bool camQuit = false;    // button pressed: put it away

// Called with each line BMO starts saying: "BMO is camera" (any capitals) brings up the camera.
void camScreenNoteLine(const char *text)
{
  String s(text);
  s.toLowerCase();
  if (s.indexOf("bmo is camera") < 0 || camStart) return;
  camStart = millis() | 1; camSnapAt = 0; camFull = false; camQuit = false;
}
bool camScreenActive() { return camStart != 0; }
void camScreenHide() { camQuit = true; }
void camScreenRedraw() { camFull = false; } // something else drew over it

static inline float camAlpha(float d) { return faceClamp(0.5f - d, 0.0f, 1.0f); }
static inline uint16_t camOver(uint16_t c, uint16_t ink, float a) { return a <= 0.0f ? c : faceMix565(ink, c, (uint8_t)(a * 255)); }

// Iris aperture radius: opens at the start (t = ms since it came up), snaps shut and reopens for
// the photo (s = ms since the photo, or -1 before it).
static float camAperture(uint32_t t, int32_t s)
{
  const float closed = 1.5f, open = CAM_IR * 0.34f;
  auto ease = [](float k) { k = faceClamp(k, 0.0f, 1.0f); return k * k * (3 - 2 * k); };
  if (t < 500) return closed + (open - closed) * ease(t / 500.0f);
  if (s < 0) return open;
  if (s < 120) return open + (closed - open) * ease(s / 120.0f);
  if (s < 180) return closed;
  return closed + (open - closed) * ease((s - 180) / 400.0f);
}

// Colour of one lens pixel. ap = aperture radius, rot = iris turn (radians).
static uint16_t camLensPixel(float x, float y, float ap, float rot)
{
  float dx = x - CAM_LX, dy = y - CAM_LY, r = faceLen(dx, dy);
  uint16_t c = CAM_BG;
  if (r > CAM_LR + 2) return c;
  c = camOver(c, CAM_RIM, camAlpha(r - CAM_LR));                     // rim
  if (r < CAM_IR + 1)
  {
    // Iris blades: spiral sectors, each shaded darker towards one edge, with a dark seam between them
    float th = atan2f(dy, dx) - rot - 1.3f * r / CAM_IR;
    const float sec = 2 * PI / CAM_BLADES;
    float f = th / sec; f -= floorf(f);                                // 0..1 across a blade
    uint16_t blade = faceMix565(CAM_IRIS2, CAM_IRIS, (uint8_t)(f * 255));
    c = camOver(c, blade, camAlpha(r - CAM_IR));
    float seam = fminf(f, 1 - f) * sec * r;                            // distance to the nearest seam
    c = camOver(c, CAM_INK, camAlpha(seam - 0.7f) * camAlpha(r - CAM_IR) * faceClamp((r - ap) * 0.5f, 0.0f, 1.0f));
    c = camOver(c, CAM_HOLE, camAlpha(r - ap));                        // the opening
    // Glints: a big crescent up-right and a thin sliver down-left
    float g1 = fmaxf(faceLen(dx - 8, dy + 6) - CAM_IR * 0.62f, -(faceLen(dx - 1, dy + 1) - CAM_IR * 0.62f));
    g1 = fmaxf(g1, -dy - CAM_IR * 0.62f); g1 = fmaxf(g1, dy + 2);      // keep the top-right part only
    g1 = fmaxf(g1, -dx);
    c = camOver(c, CAM_GLINT, camAlpha(g1));
    float g2 = fmaxf(faceLen(dx + 4, dy - 4) - CAM_IR * 0.66f, -(faceLen(dx + 1, dy - 1) - CAM_IR * 0.66f));
    g2 = fmaxf(g2, fmaxf(dx + 2, -dy - 2)); g2 = fmaxf(g2, -(dy - dx * 0.2f) + 8);
    c = camOver(c, CAM_GLINT2, camAlpha(g2));
  }
  c = camOver(c, CAM_INK, camAlpha(fabsf(r - CAM_IR) - 1.6f));       // line between rim and iris
  c = camOver(c, CAM_INK, camAlpha(fabsf(r - CAM_LR) - 2.0f));       // outer outline
  return c;
}

static void camDrawLens(uint32_t t, int32_t s)
{
  uint16_t *fb = g->getFramebuffer();
  float ap = camAperture(t, s), rot = 0.6f * (ap / (CAM_IR * 0.34f));    // blades turn as the iris opens
  int x0 = (int)(CAM_LX - CAM_LR - 3), x1 = (int)(CAM_LX + CAM_LR + 3);
  int y0 = max(0, (int)(CAM_LY - CAM_LR - 3)), y1 = min(FACE_SCREEN_H - 1, (int)(CAM_LY + CAM_LR + 3));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      fb[y * FACE_SCREEN_W + x] = camLensPixel(x + 0.5f, y + 0.5f, ap, rot);
  flushRect({(int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1});
}

static void camDrawAll(uint32_t t, int32_t s)
{
  uint16_t *fb = g->getFramebuffer();
  g->fillScreen(CAM_BG);
  for (int y = (int)(CAM_DOT_Y - CAM_DOT_R - 2); y <= (int)(CAM_DOT_Y + CAM_DOT_R + 2); y++)
    for (int x = (int)(CAM_DOT_X - CAM_DOT_R - 2); x <= (int)(CAM_DOT_X + CAM_DOT_R + 2); x++)
      fb[y * FACE_SCREEN_W + x] = camOver(CAM_BG, CAM_INK, camAlpha(faceLen(x + 0.5f - CAM_DOT_X, y + 0.5f - CAM_DOT_Y) - CAM_DOT_R));
  camDrawLens(t, s);
  g->flush();
}

// Call every frame. Returns true while the camera owns the display.
bool camScreenFrame(uint32_t now)
{
  if (!camStart) return false;
  // `now` is read before this frame's web requests, so it can be a little older than camStart
  int32_t ts = (int32_t)(now - camStart);
  uint32_t t = ts > 0 ? ts : 0;
  bool talking = talkActive() || audioBusy();
  if (!camSnapAt && !talking && t >= CAM_SNAP_MIN_MS) { camSnapAt = now | 1; audioBeep(1800, 25); } // click!
  int32_t s = camSnapAt ? (int32_t)(now - camSnapAt) : -1;
  if (camQuit || s >= CAM_AFTER_MS || t >= CAM_MAX_MS)
  {
    camStart = 0; camQuit = false;
    faceSetTheme(faceThemeIndex()); // repaint the whole face
    return false;
  }
  if (!camFull) { camDrawAll(t, s); camFull = true; }
  else if (t < 600 || (s >= 0 && s < 700)) camDrawLens(t, s); // iris moving
  return true;
}
