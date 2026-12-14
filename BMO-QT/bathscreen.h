// bathscreen.h - "FINN'S BATH TIME": big letters on a red screen that flashes: black on bright red,
// then white on dark red.
// Started from its tile on the phone page; stays up for BATH_SHOW_MS, or until the tile is tapped again,
// a face is picked or the button is pressed.
//
// Include after face.h and the canvas `g`; before web.h. (T-QT copy: same code, its bath_text.h is
// three lines sized for the 128x128 screen.)

#pragma once
#include "bath_text.h" // the lettering (made from a font on the Mac, 4-bit coverage)

#define BATH_SHOW_MS  15000 // how long it stays up
#define BATH_FLASH_MS 350   // time on each red

static const uint16_t BATH_RED    = FACE_RGB565(237, 16, 24),
                      BATH_RED_LO = FACE_RGB565(150, 0, 8),
                      BATH_INK    = FACE_RGB565(0, 0, 0),       // letters on the bright red
                      BATH_INK_LO = FACE_RGB565(255, 255, 255); // letters on the dark red

static uint32_t bathStart = 0; // 0 = not showing
static int bathDrawn = -1;     // which red is on screen (-1 = none)

void bathShow() { bathStart = millis() | 1; bathDrawn = -1; }
void bathHide() { if (bathStart) bathStart = millis() - BATH_SHOW_MS; }
bool bathActive() { return bathStart != 0; }
void bathRedraw() { bathDrawn = -1; } // something else drew over it

static void bathDraw(uint16_t bg, uint16_t ink)
{
  uint16_t *fb = g->getFramebuffer();
  for (int i = 0; i < FACE_SCREEN_W * FACE_SCREEN_H; i++) fb[i] = bg;
  uint16_t lut[16];
  for (int a = 0; a < 16; a++) lut[a] = faceMix565(ink, bg, a * 17);
  for (int y = 0; y < BATH_TH; y++)
  {
    uint16_t *row = fb + (BATH_TY + y) * FACE_SCREEN_W + BATH_TX;
    for (int x = 0; x < BATH_TW; x++)
    {
      int i = y * BATH_TW + x;
      uint8_t b = pgm_read_byte(BATH_TEXT + (i >> 1));
      uint8_t a = (i & 1) ? (b & 15) : (b >> 4);
      if (a) row[x] = lut[a];
    }
  }
  g->flush();
}

// Call every frame. Returns true while the bath screen owns the display.
bool bathFrame(uint32_t now)
{
  if (!bathStart) return false;
  // `now` is read before this frame's web requests, so it can be a little older than bathStart
  int32_t ts = (int32_t)(now - bathStart);
  uint32_t t = ts > 0 ? ts : 0;
  if (t >= BATH_SHOW_MS)
  {
    bathStart = 0;
    faceSetTheme(faceThemeIndex()); // repaint the whole face
    return false;
  }
  int which = (t / BATH_FLASH_MS) & 1;
  if (which != bathDrawn) { bathDraw(which ? BATH_RED_LO : BATH_RED, which ? BATH_INK_LO : BATH_INK); bathDrawn = which; }
  return true;
}
