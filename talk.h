// talk.h - make the face "say" a line of text: the mouth lip-syncs letter by
// letter (visemes from face.h) while the words type out as a caption along the
// bottom of the screen. When the voice plays through BMO's own speaker (audio.h),
// the mouth waits for the sound to start and closes whenever the sound goes quiet.
//
// Include after the canvas `g`, flushRect() and audio.h.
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
#define TALK_AUDIO_WAIT_MS 6000           // give up waiting for the speaker sound after this
#define TALK_QUIET    0.07f               // speaker quieter than this: mouth closed

static char talkText[TALK_MAX + 1];
static int talkLen = 0, talkPos = 0, talkLineStart = 0, talkLineEnd = 0;
static bool talkOn = false, talkDirty = false;
static uint32_t talkNextAt = 0, talkEndAt = 0;
static float talkScale = 1.0f; // stretches the timing to match a known audio length
static bool talkUsesAudio = false, talkWaitAudio = false; // voice on BMO's speaker; waiting for it to start
static uint32_t talkWaitSince = 0;
static int talkCurV = VIS_REST; // mouth shape from the letters (before the loudness check)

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

// The line is done (any sound still playing is left to finish).
static void talkFinish()
{
  if (!talkOn) return;
  talkOn = false;
  faceSay(-1);
  talkClearStrip();
}

// Cut the line off, sound included.
void talkStop()
{
  audioStop();
  talkFinish();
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

// Say `text`. If audioMs > 0 (the voice is playing, on the phone or on BMO), the mouth
// timing is stretched to last that long so it stays in step with the sound.
// boardAudio: the voice is streaming to BMO's speaker (audioStart() was just called).
void talkStart(const char *text, uint32_t audioMs = 0, bool boardAudio = false)
{
  if (!boardAudio) audioStop();
  talkUsesAudio = talkWaitAudio = boardAudio;
  talkWaitSince = millis();
  talkCurV = VIS_REST;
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

static void talkSetV(int v) { talkCurV = v; faceSay(v); }

static bool talkStep1(uint32_t now) // one letter; false = nothing more to do this frame
{
  if (talkEndAt)
  {
    if ((int32_t)(now - talkEndAt) >= 0 && !talkUsesAudio) talkFinish(); // (with sound: ends when the sound does)
    return false;
  }

  if (talkPos >= talkLineEnd) // caption line finished
  {
    talkSetV(VIS_REST);
    if (talkLineEnd >= talkLen) { talkEndAt = now + (TALK_CAPTIONS ? TALK_END_MS : 250); return false; }
    talkLineStart = talkPos = talkSkipSpaces(talkLineEnd);
    talkLineEnd = talkLineFrom(talkLineStart);
    talkNextAt += (TALK_CAPTIONS ? TALK_LINE_MS : (uint32_t)(TALK_SPACE_MS * talkScale)); // page pause only matters with captions
    talkDirty = true;
    return true;
  }

  int len;
  int v = talkViseme(talkPos, len);
  char c = talkText[talkPos];
  talkSetV(v);
  talkPos += len;
  uint32_t wait = TALK_CHAR_MS * len;
  if (c == ' ') wait = TALK_SPACE_MS;
  else if (c == ',' || c == ';' || c == ':') wait = TALK_COMMA_MS;
  else if (c == '.' || c == '!' || c == '?') wait = TALK_STOP_MS;
  talkNextAt += (uint32_t)(wait * talkScale);
  talkDirty = true;
  return true;
}

// Letter-by-letter part of talkUpdate(). `now` is the speech clock: millis() when silent or on the
// phone, or how much of the clip BMO's speaker has played. Each letter is due a fixed time after the
// previous one (not after the frame that showed it), and letters that fell behind are skipped, so the
// mouth never drifts behind the voice.
static void talkStep(uint32_t now)
{
  for (int guard = 0; guard < 64 && talkOn && (int32_t)(now - talkNextAt) >= 0; guard++)
    if (!talkStep1(now)) break;
}

// Advance the speech. Call once per frame before the face update.
void talkUpdate(uint32_t now)
{
  if (!talkOn) return;
  // Hold the mouth shut until BMO's speaker actually starts. (Signed time compare: `now` is read
  // before this frame's web requests, so it can be a little older than talkWaitSince.)
  if (talkWaitAudio)
  {
    if (audioIsPlaying()) { talkWaitAudio = false; talkNextAt = 0; } // speech clock = audio played, from 0
    else if ((int32_t)(now - talkWaitSince) > TALK_AUDIO_WAIT_MS) { talkWaitAudio = talkUsesAudio = false; talkScale = 1.0f; talkNextAt = now; }
    else { faceSay(VIS_REST); return; }
  }
  if (!talkUsesAudio) { talkStep(now); return; }
  if (!audioBusy()) { talkFinish(); return; } // the sound has finished: so has the line
  talkStep(audioPlayedMs());
  if (!talkOn) return;
  // Follow the sound: shut when quiet; open when loud even if the letter timing has drifted
  float lv = audioLevel();
  int v = talkCurV;
  if (lv < TALK_QUIET) v = VIS_REST;
  else if (v == VIS_REST || v == VIS_BMP) v = lv > 0.35f ? VIS_AEI : VIS_CDG;
  faceSay(v);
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
