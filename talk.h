// talk.h - make the face "say" a line of text: the mouth lip-syncs letter by
// letter (visemes from face.h) while the words type out as a caption along the
// bottom of the screen. When a speaker is added, the same timing can drive audio.
//
// Include after the canvas `g` and flushRect() are defined.
#pragma once

#define TALK_CAPTIONS 0                   // 1 = also type the words along the bottom of the screen
#define TALK_MAX   240                    // longest line we accept
#define CAP_Y      154                    // caption strip (below the mouth)
#define CAP_H      (FACE_SCREEN_H - CAP_Y)
#define CAP_CHARS  26                     // 12 px per char at text size 2
#define TALK_CHAR_MS  70                  // per letter
#define TALK_SPACE_MS 80
#define TALK_COMMA_MS 240
#define TALK_STOP_MS  420                 // . ! ?
#define TALK_LINE_MS  450                 // pause before the next caption line
#define TALK_END_MS   1600                // caption stays up after the last word

static char talkText[TALK_MAX + 1];
static int talkLen = 0, talkPos = 0, talkLineStart = 0, talkLineEnd = 0;
static bool talkOn = false, talkDirty = false;
static uint32_t talkNextAt = 0, talkEndAt = 0;
static float talkScale = 1.0f; // stretches the timing to match a known audio length

bool talkActive() { return talkOn; }
const char *talkCurrent() { return talkOn ? talkText : ""; }

// Copy text, turning iPhone "smart" punctuation into ASCII the built-in font has.
static void talkSanitize(const char *in)
{
  talkLen = 0;
  const uint8_t *p = (const uint8_t *)in;
  while (*p && talkLen < TALK_MAX)
  {
    uint8_t c = *p;
    if (c == 0xE2 && p[1] == 0x80) // general punctuation block
    {
      uint8_t d = p[2];
      const char *rep = (d == 0x98 || d == 0x99) ? "'" : (d == 0x9C || d == 0x9D) ? "\"" : (d == 0xA6) ? "..." : (d == 0x93 || d == 0x94) ? "-" : "";
      for (; *rep && talkLen < TALK_MAX; rep++) talkText[talkLen++] = *rep;
      p += 3;
      continue;
    }
    if (c >= 0x80) { p++; while ((*p & 0xC0) == 0x80) p++; continue; } // other non-ASCII (emoji etc.): skip
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c >= 0x20) talkText[talkLen++] = c;
    p++;
  }
  talkText[talkLen] = 0;
}

// One caption line starting at s: up to CAP_CHARS, broken at a space when possible.
static int talkLineFrom(int s)
{
  int e = s + CAP_CHARS;
  if (e >= talkLen) return talkLen;
  for (int i = e; i > s; i--)
    if (talkText[i] == ' ') return i;
  return e; // one long word: hard split
}
static int talkSkipSpaces(int i) { while (i < talkLen && talkText[i] == ' ') i++; return i; }

// Mouth shape for the letter at i (and how many letters it covers: th/ch/sh are one sound).
static int talkViseme(int i, int &len)
{
  char c = tolower(talkText[i]), n = (i + 1 < talkLen) ? tolower(talkText[i + 1]) : 0;
  len = 1;
  if (n == 'h' && (c == 't' || c == 'c' || c == 's')) { len = 2; return c == 't' ? VIS_TH : VIS_CH; }
  switch (c)
  {
  case 'a': case 'i':           return VIS_AEI;
  case 'e':                     return VIS_E;
  case 'o':                     return VIS_O;
  case 'u':                     return VIS_U;
  case 'q': case 'w':           return VIS_QW;
  case 'l':                     return VIS_L;
  case 'n':                     return VIS_N;
  case 'b': case 'm': case 'p': return VIS_BMP;
  case 'f': case 'v':           return VIS_FV;
  case 'j':                     return VIS_CH;
  default:
    if (isalpha(c)) return VIS_CDG;
    if (isdigit(c)) return VIS_AEI;
    return VIS_REST;
  }
}

static void talkClearStrip()
{
  if (!TALK_CAPTIONS) return;
  g->fillRect(0, CAP_Y, FACE_SCREEN_W, CAP_H, faceBackground());
  flushRect({0, CAP_Y, FACE_SCREEN_W - 1, FACE_SCREEN_H - 1});
}

void talkStop()
{
  if (!talkOn) return;
  talkOn = false;
  faceSay(-1);
  talkClearStrip();
}

// Rough natural length of the speech in ms (same per-letter rules as talkUpdate)
static uint32_t talkNaturalMs()
{
  uint32_t ms = 0;
  for (int i = talkSkipSpaces(0); i < talkLen;)
  {
    int len;
    talkViseme(i, len);
    char c = talkText[i];
    ms += (c == ' ') ? TALK_SPACE_MS : (c == ',' || c == ';' || c == ':') ? TALK_COMMA_MS
        : (c == '.' || c == '!' || c == '?') ? TALK_STOP_MS : TALK_CHAR_MS * len;
    i += len;
  }
  return ms ? ms : 1;
}

// Say `text`. If audioMs > 0 (the phone is playing the voice), the mouth timing is
// stretched to last that long so it stays in step with the sound.
void talkStart(const char *text, uint32_t audioMs = 0)
{
  talkSanitize(text);
  int s = talkSkipSpaces(0);
  if (s >= talkLen) { talkStop(); return; }
  talkScale = audioMs ? fminf(fmaxf((float)audioMs / talkNaturalMs(), 0.4f), 3.0f) : 1.0f;
  talkOn = true;
  talkLineStart = talkPos = s;
  talkLineEnd = talkLineFrom(s);
  talkNextAt = millis();
  talkEndAt = 0;
  talkDirty = true;
}

// Advance the speech. Call once per frame before the face update.
void talkUpdate(uint32_t now)
{
  if (!talkOn) return;
  if (talkEndAt)
  {
    if ((int32_t)(now - talkEndAt) >= 0) talkStop();
    return;
  }
  if ((int32_t)(now - talkNextAt) < 0) return;

  if (talkPos >= talkLineEnd) // caption line finished
  {
    faceSay(VIS_REST);
    if (talkLineEnd >= talkLen) { talkEndAt = now + (TALK_CAPTIONS ? TALK_END_MS : 250); return; }
    talkLineStart = talkPos = talkSkipSpaces(talkLineEnd);
    talkLineEnd = talkLineFrom(talkLineStart);
    talkNextAt = now + (TALK_CAPTIONS ? TALK_LINE_MS : (uint32_t)(TALK_SPACE_MS * talkScale)); // page pause only matters with captions
    talkDirty = true;
    return;
  }

  int len;
  int v = talkViseme(talkPos, len);
  char c = talkText[talkPos];
  faceSay(v);
  talkPos += len;
  uint32_t wait = TALK_CHAR_MS * len;
  if (c == ' ') wait = TALK_SPACE_MS;
  else if (c == ',' || c == ';' || c == ':') wait = TALK_COMMA_MS;
  else if (c == '.' || c == '!' || c == '?') wait = TALK_STOP_MS;
  talkNextAt = now + (uint32_t)(wait * talkScale);
  talkDirty = true;
}

// Draw the caption into the framebuffer. Call after faceRender(), before flushing
// its rects: if a face rect reached into the strip it gets the caption back on top.
void talkPaint(const FaceRect *rects, int n)
{
  if (!talkOn || !TALK_CAPTIONS) return;
  bool overlap = false;
  for (int i = 0; i < n; i++)
    if (rects[i].y1 >= CAP_Y) overlap = true;
  if (!talkDirty && !overlap) return;
  const FaceTheme &th = faceTheme();
  g->fillRect(0, CAP_Y, FACE_SCREEN_W, CAP_H, th.bg);
  g->setTextSize(2);
  g->setTextColor(th.ink);
  int x = (FACE_SCREEN_W - (talkLineEnd - talkLineStart) * 12) / 2; // centred on the whole line, so it doesn't slide
  g->setCursor(x < 0 ? 0 : x, CAP_Y + 1);
  for (int i = talkLineStart; i < talkPos && i < talkLineEnd; i++) g->print(talkText[i]);
  if (talkDirty) flushRect({0, CAP_Y, FACE_SCREEN_W - 1, FACE_SCREEN_H - 1});
  talkDirty = false;
}
