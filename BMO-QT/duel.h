// ===================== QUICK DRAW — retro gunslinger duel mini-game =====================
// An original high-noon showdown that pops up every few minutes between faces.
// Two 8-bit Abe Lincolns face off on flat colour bands: "READY..." then "DRAW!" —
// the faster hand wins the round, the loser's hat goes flying. First to 2 wins.
//
// Plays itself (computer vs computer). Press a button during a duel to take over the
// left gunslinger: press the moment you see DRAW!. Press too early and you forfeit
// the round. Hold the left button to leave the duel.
//
// T-QT copy: laid out for the 128x128 screen (a 64x64 art grid of 2x2 pixels), no status LED.
// Drawn on a chunky grid (DP screen pixels per art pixel), full-frame redraw.
// Include after the canvas `g` is defined.

#pragma once

const int DP = 2;                   // screen pixels per art pixel
const int DGW = FACE_SCREEN_W / DP; // 64 art pixels wide
const int DGH = FACE_SCREEN_H / DP; // 64 art pixels tall
#define DUEL_MIN_GAP_S 30           // auto duel every 30 s (after the last one ends)
#define DUEL_MAX_GAP_S 30
#define DUEL_WIN_ROUNDS 2
#define D_NAME_L "REBECCA"          // left gunslinger (red hat band); you take her place when you press a button
#define D_NAME_R "DARREN"           // right gunslinger (white hat band)

// ---- colours ----
#define DC FACE_RGB565
// Flat 8-bit look: yellow, cyan and magenta bands, like the Lincoln game in the show
static const uint16_t D_BAND1 = DC(255, 232, 40), D_BAND2 = DC(70, 205, 245), D_BAND3 = DC(235, 50, 205);
static const uint16_t D_INK = DC(16, 14, 18);
static const uint16_t D_SKIN = DC(240, 190, 140), D_EYE = D_INK, D_BELT = D_INK;
static const uint16_t D_BOOT = D_INK, D_GUN = DC(190, 190, 200);
static const uint16_t D_SHIRT = DC(250, 250, 250), D_BEARD = DC(40, 30, 28);
static const uint16_t D_HUD = D_INK, D_HUD2 = DC(140, 140, 150), D_HUDTXT = DC(255, 255, 255);

struct DuelPal { uint16_t hat, band, shirt, vest, scarf, pants; };
static const DuelPal D_PAL_L = {D_INK, DC(220, 40, 40), D_INK, D_INK, D_INK, D_INK};    // red hat band
static const DuelPal D_PAL_R = {D_INK, DC(255, 255, 255), D_INK, D_INK, D_INK, D_INK};  // white hat band

// ---- sprites: 8-bit Abe Lincolns (facing right; '.' = transparent) ----
// Stovepipe hat, chin-curtain beard, black frock coat with tails, white shirt front and bow tie.
// Body is 14 wide x 13 tall; the hat (6 x 6) sits on top. D = hair/beard, W = shirt, K = eye/bow tie.
static const char *const D_IDLE[] = {
  "....DSSS......",
  "....DSKS......",
  "....DDSS......",
  ".....DDD......",
  "...CCWWC......",
  "...CCKWC......",
  "...CCWWC......",
  "...SCCCCS.....",
  "...CCCCC......",
  "...CC.CCG.....",
  "...PP..PP.....",
  "...PP..PP.....",
  "..OOO..OOO....",
};
static const char *const D_DRAWN[] = { // arm straight out with the pistol
  "....DSSS......",
  "....DSKS......",
  "....DDSS......",
  ".....DDD......",
  "...CCWWC......",
  "...CCKWC......",
  "...CCWWCCCSGG.",
  "...SCCCC......",
  "...CCCCC......",
  "...CC.CC......",
  "...PP..PP.....",
  "...PP..PP.....",
  "..OOO..OOO....",
};
// Knocked flat on his back (head away from the opponent)
static const char *const D_DEAD[] = {
  ".SSDCCCCCCPPPO",
  "DSKDWWCCCCPPPO",
  ".SSDCCCCCC....",
};
static const char *const D_HAT[] = { // stovepipe; h = hat band (the player's colour)
  ".HHHH.",
  ".HHHH.",
  ".HHHH.",
  ".hhhh.",
  ".HHHH.",
  "HHHHHH",
};
const int D_BW = 14, D_BODY_H = 13, D_BODY_Y = 35, D_FEET = 47, D_HUD_Y = 50;
const int D_HAT_W = 6, D_HAT_H = 6, D_ARM_Y = D_BODY_Y + 6; // the drawn arm's row (muzzle flash, smoke)
const int D_LX = 6, D_RX = DGW - 6 - D_BW;

static inline void dpx(int x, int y, int w, int h, uint16_t c) { g->fillRect(x * DP, y * DP, w * DP, h * DP, c); }

static uint16_t dCol(char ch, const DuelPal &p)
{
  switch (ch)
  {
  case 'H': return p.hat;   case 'h': return p.band;  case 'C': return p.shirt;
  case 'V': return p.vest;  case 'B': return p.scarf; case 'P': return p.pants;
  case 'S': return D_SKIN;  case 'K': return D_EYE;   case 'L': return D_BELT;
  case 'O': return D_BOOT;  case 'W': return D_SHIRT; case 'D': return D_BEARD;
  default:  return D_GUN;
  }
}

static void dSprite(const char *const *rows, int n, int x, int y, bool flip, const DuelPal &p)
{
  int w = strlen(rows[0]);
  for (int r = 0; r < n; r++)
    for (int c = 0; c < w; c++)
    {
      char ch = rows[r][c];
      if (ch == '.') continue;
      dpx(flip ? x + (w - 1 - c) : x + c, y + r, 1, 1, dCol(ch, p));
    }
}

// Centered text with a dark outline all round (readable on the bright bands; built-in 6x8 font, scaled)
static void dText(const char *s, int size, int y, uint16_t col, int cx = FACE_SCREEN_W / 2)
{
  int w = strlen(s) * 6 * size - size;
  int o = size > 1 ? size / 2 + 1 : 1; // outline thickness in screen pixels
  g->setTextSize(size);
  g->setTextColor(DC(30, 10, 30));
  for (int dy = -o; dy <= o; dy += o)
    for (int dx = -o; dx <= o; dx += o)
      if (dx || dy) { g->setCursor(cx - w / 2 + dx, y + dy); g->print(s); }
  g->setTextColor(col);
  g->setCursor(cx - w / 2, y); g->print(s);
}

// ---- state ----
enum DuelPhase { D_INTRO, D_READY, D_DRAW, D_SHOT, D_MATCHEND };
static bool duelOn = false, duelHuman = false;
static DuelPhase dPhase;
static int dScore[2], dRound, dWinner, dResult = 0; // dResult: +1 you won, -1 you lost, 0 cpu-only
static bool dFoul, dHit;
static uint32_t dPhaseT, dReadyMs, dRt[2], dReact, dFireT, dHitT, dMsgUntil;
static char dMsg[24];
static const uint32_t D_RT_NONE = 0xFFFFFFFF;
volatile bool duelPressFlag = false;
volatile uint32_t duelPressMs = 0;

// Button falling edge (either button): exact press time for reaction timing
void ARDUINO_ISR_ATTR duelIsr()
{
  static uint32_t last = 0;
  uint32_t m = millis();
  if (m - last > 120) { duelPressMs = m; duelPressFlag = true; }
  last = m;
}

static void dSetPhase(DuelPhase p, uint32_t now)
{
  dPhase = p;
  dPhaseT = now;
  if (p == D_READY)
  {
    dReadyMs = random(1500, 3600);
    dRt[0] = dRt[1] = D_RT_NONE;
    dWinner = -1; dFoul = false; dHit = false;
  }
  else if (p == D_DRAW)
  {
    dRt[0] = duelHuman ? D_RT_NONE : random(170, 460);
    dRt[1] = random(duelHuman ? 240 : 170, duelHuman ? 560 : 460);
  }
}

void duelStart(bool human)
{
  duelOn = true; duelHuman = human; dResult = 0;
  dScore[0] = dScore[1] = 0; dRound = 1;
  dMsgUntil = 0;
  duelPressFlag = false;
  dSetPhase(D_INTRO, millis());
}
bool duelActive() { return duelOn; }
int duelResult() { return dResult; }
void duelStop() { duelOn = false; }

static void dShoot(int winner, uint32_t fireAt, bool foul)
{
  dWinner = winner; dFoul = foul; dHit = false;
  dFireT = fireAt;
  dPhase = D_SHOT; dPhaseT = millis();
}

static void dHandlePress(uint32_t pm, uint32_t now)
{
  if (!duelHuman)
  {
    duelHuman = true; // you take over the left gunslinger
    if (dPhase == D_DRAW && dRt[0] == D_RT_NONE) { dRt[0] = pm - dPhaseT; return; }
    if (dPhase == D_INTRO || dPhase == D_READY)
    {
      strcpy(dMsg, "YOU'RE IN!"); dMsgUntil = now + 1300;
      dSetPhase(D_READY, now);
      dReadyMs += 1300;
    }
    return;
  }
  if (dPhase == D_READY || (dPhase == D_DRAW && (int32_t)(pm - dPhaseT) < 0))
    dShoot(1, now + 450, true); // jumped the gun: forfeit, he takes his time
  else if (dPhase == D_DRAW && dRt[0] == D_RT_NONE)
    dRt[0] = pm - dPhaseT;
}

// ---- drawing ----
static void dDrawScene(uint32_t now)
{
  dpx(0, 0, DGW, 15, D_BAND1);
  dpx(0, 15, DGW, 15, D_BAND2);
  dpx(0, 30, DGW, D_HUD_Y - 30, D_BAND3);
}

static void dDrawHud()
{
  dpx(0, D_HUD_Y, DGW, DGH - D_HUD_Y, D_HUD);
  dpx(0, D_HUD_Y, DGW, 1, D_HUD2);
  // two rows: names on top, scores (big) under them, round number in the middle
  char buf[16];
  int ty = D_HUD_Y * DP + 3;
  const char *nl = duelHuman ? "YOU" : D_NAME_L, *nr = duelHuman ? "CPU" : D_NAME_R;
  g->setTextSize(1); g->setTextColor(D_HUDTXT);
  g->setCursor(4, ty); g->print(nl);
  g->setCursor(FACE_SCREEN_W - 4 - (strlen(nr) * 6 - 1), ty); g->print(nr);
  g->setTextSize(2);
  snprintf(buf, sizeof buf, "%d", dScore[0]);
  g->setCursor(4, ty + 9); g->print(buf);
  snprintf(buf, sizeof buf, "%d", dScore[1]);
  g->setCursor(FACE_SCREEN_W - 4 - 11, ty + 9); g->print(buf);
  snprintf(buf, sizeof buf, "R%d", dRound);
  g->setTextSize(1); g->setTextColor(D_HUD2);
  g->setCursor(FACE_SCREEN_W / 2 - 6, ty + 13); g->print(buf);
}

// pose: 0 idle, 1 drawn, 2 dead
static void dDrawCowboy(int side, int pose, uint32_t now)
{
  bool flip = side == 1;
  int x = side ? D_RX : D_LX;
  const DuelPal &p = side ? D_PAL_R : D_PAL_L;
  int hatOff = flip ? D_BW - 3 - D_HAT_W : 3; // brim centred over the head
  if (pose == 2)
  {
    dSprite(D_DEAD, 3, flip ? x + 3 : x - 3, D_FEET - 2, flip, p);
    // hat flies up and back, lands in the dirt
    float t = (now - dHitT) / 1000.0f;
    int dir = flip ? 1 : -1;
    float hx = x + hatOff + dir * 12.0f * fminf(t, 0.8f);
    float hy = (D_BODY_Y - D_HAT_H) - 30.0f * t + 60.0f * t * t;
    if (hy > D_FEET + 1 - D_HAT_H) hy = D_FEET + 1 - D_HAT_H; // lands brim-down on the ground
    dSprite(D_HAT, D_HAT_H, (int)hx, (int)hy, flip, p);
    return;
  }
  dSprite(pose ? D_DRAWN : D_IDLE, D_BODY_H, x, D_BODY_Y, flip, p);
  dSprite(D_HAT, D_HAT_H, x + hatOff, D_BODY_Y - D_HAT_H, flip, p);
}

static int dMuzzleX(int side) { return side ? D_RX : D_LX + D_BW - 1; }

static void dDrawSmoke(int side, uint32_t now)
{
  int mx = dMuzzleX(side) + (side ? -1 : 1), my = D_ARM_Y;
  for (int i = 0; i < 4; i++)
  {
    int32_t age = (int32_t)(now - dFireT) - 150 - i * 220;
    if (age <= 0 || age > 1500) continue;
    int yy = my - age / 160;
    int xx = mx + (int)(sinf(age / 220.0f + i) * 1.5f) + (side ? -1 : 1) * (age / 500);
    uint8_t v = 230 - age / 10;
    dpx(xx, yy, 1, 1, DC(v, v, v));
  }
}

// Run one frame of the duel; returns false when the match is over.
bool duelFrame(uint32_t now)
{
  if (duelPressFlag)
  {
    duelPressFlag = false;
    dHandlePress(duelPressMs, now);
  }

  uint32_t el = now - dPhaseT;
  // ---- logic ----
  switch (dPhase)
  {
  case D_INTRO:
    if (el > 2200) dSetPhase(D_READY, now);
    break;
  case D_READY:
    if (el > dReadyMs) dSetPhase(D_DRAW, now);
    break;
  case D_DRAW:
  {
    uint32_t first = min(dRt[0], dRt[1]);
    if (el >= first)
    {
      dReact = first;
      dShoot(dRt[0] <= dRt[1] ? 0 : 1, now, false);
    }
    break;
  }
  case D_SHOT:
    if (!dHit && (int32_t)(now - dFireT) >= 110)
    {
      dHit = true; dHitT = now;
      dScore[dWinner]++;
    }
    if (dHit && now - dHitT > 2000)
    {
      if (dScore[dWinner] >= DUEL_WIN_ROUNDS)
      {
        dSetPhase(D_MATCHEND, now);
        if (duelHuman) dResult = dWinner == 0 ? 1 : -1;
      }
      else
      {
        dRound++;
        dSetPhase(D_READY, now);
      }
    }
    break;
  case D_MATCHEND:
    if (el > 3200) { duelOn = false; return false; }
    break;
  }

  // ---- draw ----
  dDrawScene(now);

  // poses
  int pose[2] = {0, 0};
  if (dPhase == D_SHOT || dPhase == D_MATCHEND)
  {
    int w = dWinner, l = 1 - w;
    bool fired = (int32_t)(now - dFireT) >= 0;
    pose[w] = fired ? 1 : 0;
    if (dHit) pose[l] = 2;
    else if (dFoul || (dRt[l] != D_RT_NONE && dRt[l] < dReact + (now - dFireT))) pose[l] = 1; // was reaching too
  }
  else if (dPhase == D_DRAW)
  {
    for (int s = 0; s < 2; s++) pose[s] = (dRt[s] != D_RT_NONE && el >= dRt[s]) ? 1 : 0;
  }
  dDrawCowboy(0, pose[0], now);
  dDrawCowboy(1, pose[1], now);

  // muzzle flash + bullet + smoke
  if (dPhase == D_SHOT || dPhase == D_MATCHEND)
  {
    int32_t tf = (int32_t)(now - dFireT);
    int w = dWinner, dir = w ? -1 : 1;
    int mx = dMuzzleX(w) + dir, my = D_ARM_Y;
    if (tf >= 0 && tf < 90)
    {
      dpx(mx, my - 1, 1, 3, DC(255, 240, 160));
      dpx(mx + dir, my, 1, 1, 0xFFFF);
      dpx(mx, my, 1, 1, 0xFFFF);
    }
    if (tf >= 0 && tf < 110)
    {
      int tx = w ? D_LX + 6 : D_RX + 7;
      int bx = mx + (tx - mx) * tf / 110;
      dpx(dir > 0 ? bx - 2 : bx, my, 3, 1, DC(255, 220, 90));
    }
    if (tf > 0) dDrawSmoke(w, now);
  }

  // ---- text ----
  char buf[24];
  switch (dPhase)
  {
  case D_INTRO:
    dText("HIGH", 3, 6, DC(255, 236, 170));
    dText("NOON", 3, 32, DC(255, 236, 170));
    dText(duelHuman ? "PRESS AT DRAW!" : "PRESS TO PLAY", 1, 60, DC(255, 255, 255));
    break;
  case D_READY:
  {
    int dots = (el / 350) % 4;
    snprintf(buf, sizeof buf, "READY%.*s", dots, "...");
    dText(buf, 2, 22, 0xFFFF);
    break;
  }
  case D_DRAW:
    dText("DRAW!", 4, 14, ((el / 90) & 1) ? DC(255, 60, 40) : DC(255, 230, 60));
    break;
  case D_SHOT:
    if (dFoul) dText("TOO SOON!", 2, 14, DC(255, 90, 70));
    else
    {
      snprintf(buf, sizeof buf, "%u.%02us", (unsigned)(dReact / 1000), (unsigned)((dReact % 1000) / 10));
      dText(buf, 2, 14, DC(255, 236, 170));
    }
    if (dHit)
    {
      const char *who = duelHuman ? (dWinner ? "CPU" : "YOU") : (dWinner ? D_NAME_R : D_NAME_L);
      snprintf(buf, sizeof buf, "%s +1", who);
      dText(buf, 1, 42, 0xFFFF);
    }
    break;
  case D_MATCHEND:
    if (duelHuman) { dText("YOU", 3, 6, dWinner ? DC(255, 110, 90) : DC(255, 236, 120)); dText(dWinner ? "LOSE!" : "WIN!", 3, 32, dWinner ? DC(255, 110, 90) : DC(255, 236, 120)); }
    else { dText(dWinner ? D_NAME_R : D_NAME_L, 2, 10, DC(255, 236, 170)); dText("WINS!", 2, 32, DC(255, 236, 170)); }
    break;
  }
  if ((int32_t)(dMsgUntil - now) > 0) dText(dMsg, 1, 52, DC(160, 255, 180));

  dDrawHud();
  g->flush();

  return true;
}
