// volscreen.h - BMO's volume screen: four ")" sound waves that fill in as the volume goes up,
// and a row of dashes under them (one per 10 %). Shown for a moment whenever the volume changes,
// then the face comes back. Drawn at full resolution with soft (anti-aliased) edges, in the theme colours.
//
// Include after face.h, the canvas `g` and audio.h; before web.h.

#pragma once

#define VOL_SHOW_MS  1500 // how long the screen stays up after the last change
#define VOL_ARCS     4    // sound waves
#define VOL_DASHES   10   // level dashes (10 % each)

static uint32_t volShowUntil = 0;
static int volDrawn = -1; // volume on screen now (-1 = screen not up)

// Show (or keep showing) the volume screen.
void volScreenShow() { volShowUntil = millis() + VOL_SHOW_MS; }

// Signed distance to a ")" wave: an arc opening left with its tip (apex) at (ax, ay),
// half-height hh, stroke half-width w0 in the middle, thinner towards the ends.
static float volArcDist(float px, float py, float ax, float ay, float hh, float w0)
{
  const float sn = 0.8f, cs = 0.6f; // half-angle of the arc (about 53 degrees)
  float R = hh / sn;
  float x = px - (ax - R), y = fabsf(py - ay); // relative to the arc's centre, folded about its middle
  float t = faceClamp(y / hh, 0.0f, 1.0f);
  float w = w0 * (1.0f - 0.45f * t * t);       // bean shape: fat middle, slimmer ends
  if (cs * y > sn * x) return faceLen(x - cs * R, y - sn * R) - w0 * 0.55f; // past an end: round cap
  return fabsf(faceLen(x, y) - R) - w;
}

// Signed distance to a rounded box centred at (cx, cy) with half-sizes bx, by and corner radius r.
static float volBoxDist(float px, float py, float cx, float cy, float bx, float by, float r)
{
  float qx = fabsf(px - cx) - bx + r, qy = fabsf(py - cy) - by + r;
  return faceLen(fmaxf(qx, 0.0f), fmaxf(qy, 0.0f)) + fminf(fmaxf(qx, qy), 0.0f) - r;
}

// Paint one shape into the framebuffer: filled when on, a thin outline when off.
template <typename F>
static void volPaint(uint16_t *fb, int x0, int y0, int x1, int y1, bool on, uint16_t ink, F dist)
{
  x0 = max(x0, 0); y0 = max(y0, 0); x1 = min(x1, FACE_SCREEN_W - 1); y1 = min(y1, FACE_SCREEN_H - 1);
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
    {
      float d = dist(x + 0.5f, y + 0.5f);
      if (!on) d = fabsf(d + 1.4f) - 1.4f; // outline about 3 px wide, inside the shape's edge
      float a = faceClamp(0.5f - d, 0.0f, 1.0f);
      if (a > 0.0f) { uint16_t &p = fb[y * FACE_SCREEN_W + x]; p = faceMix565(ink, p, (uint8_t)(a * 255)); }
    }
}

static void volDraw(int vol)
{
  const FaceTheme &th = faceTheme();
  uint16_t *fb = g->getFramebuffer();
  g->fillScreen(th.bg);

  // Sound waves: each lights up for its quarter of the range (any sound at all lights the first)
  int arcsOn = (vol + 24) / 25;
  static const float AX[VOL_ARCS] = {87, 137, 192, 247}, HH[VOL_ARCS] = {26, 36, 46, 56};
  const float AY = 70, W0 = 8;
  for (int i = 0; i < VOL_ARCS; i++)
  {
    float ax = AX[i], hh = HH[i], R = hh / 0.8f;
    int left = (int)(ax - R * 0.4f - W0) - 2, right = (int)(ax + W0) + 2;
    volPaint(fb, left, (int)(AY - hh - W0) - 2, right, (int)(AY + hh + W0) + 2, i < arcsOn, th.ink,
             [=](float x, float y) { return volArcDist(x, y, ax, AY, hh, W0); });
  }

  // Level dashes, one per 10 %
  int dashesOn = (vol + 5) / 10;
  const float DY = 148, DW = 15, DH = 8, GAP = 6;
  float x = (FACE_SCREEN_W - (VOL_DASHES * DW + (VOL_DASHES - 1) * GAP)) / 2;
  for (int i = 0; i < VOL_DASHES; i++, x += DW + GAP)
  {
    float cx = x + DW / 2;
    volPaint(fb, (int)x - 1, (int)(DY - DH / 2) - 1, (int)(x + DW) + 1, (int)(DY + DH / 2) + 1, i < dashesOn, th.ink,
             [=](float px, float py) { return volBoxDist(px, py, cx, DY, DW / 2, DH / 2, 2.0f); });
  }
  g->flush();
}

// Call every frame. Returns true while the volume screen owns the display.
bool volScreenFrame(uint32_t now)
{
  if (volDrawn < 0 && !volShowUntil) return false;
  if ((int32_t)(now - volShowUntil) >= 0)
  {
    volShowUntil = 0;
    if (volDrawn >= 0) { volDrawn = -1; faceSetTheme(faceThemeIndex()); } // repaint the whole face
    return false;
  }
  int v = audioVolume();
  if (v != volDrawn) { volDraw(v); volDrawn = v; } // redraw only when the level changes
  return true;
}
