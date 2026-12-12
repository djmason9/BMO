// face.h - cute glowing robot face, ported from Micro-Macintosh to the
// Waveshare ESP32-C6-LCD-1.47 (320x172 landscape).
//
// Glowing white eyes and mouth on a black screen. The eyes look around, blink,
// and switch between shapes (pills, happy arcs, hearts, stars, > < squints,
// dizzy spirals). The mouth smiles, grins, says "oh", whistles, wobbles...
//
// Shapes are signed distance fields (SDFs) with smooth anti-aliased edges.
// The ESP32-C6 has no FPU (all float math is software), so to keep ~40 fps:
//  - render at half resolution (160x86, same geometry as the original 128x128
//    version) into an 8-bit coverage buffer, then upscale 2x (bilinear);
//  - evaluate the SDF only near each shape, in 2x2 blocks that are skipped or
//    filled outright when clearly outside/inside;
//  - make the glow with an integer blur instead of evaluating the SDF across it;
//  - redraw and push to the panel only the rectangles around each eye and the
//    mouth that changed (the panel SPI is the other big cost).
//
// Usage:
//   faceBegin();                                     // once
//   faceUpdate(millis());                            // every frame: animation state
//   FaceRect r[FACE_PARTS];
//   int n = faceRender(canvas->getFramebuffer(), r); // then push those n rects
//   facePoke();                                      // optional: make it react

#pragma once
#include <Arduino.h>

// ---- Themes ----
// MINT: dark features on a mint-teal screen; open mouths get an outline,
//       a row of teeth and a coloured inside. No glow.
// GLOW: the original glowing white face on black.
#define FACE_RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
struct FaceTheme
{
  uint16_t bg, ink, fill, teeth; // background, features, mouth inside, teeth
  bool glow;                     // soft halo around features
  float eyeScaleW, eyeScaleH;    // size of the normal (pill) eyes
  bool openMouthDetail;          // outline + teeth + inside for open mouths
  float mouthScale;              // mouth width / curve / opening
  float mouthDY;                 // move the mouth up (-) or down (+)
  float mouthRound;              // extra corner rounding for open mouths
  float openSmile;               // open mouths curve up at the corners (bean shape)
  float arcSize, lineW;          // ^ eye size, stroke width of ^ and > < eyes
  uint16_t tongue;               // tongue colour (lighter than the mouth inside)
};
enum { FACE_THEME_MINT, FACE_THEME_GLOW, FACE_THEME_COUNT };
static const FaceTheme FACE_THEMES[FACE_THEME_COUNT] = {
  {FACE_RGB565(215, 255, 220), FACE_RGB565(14, 26, 24), FACE_RGB565(40, 112, 82), FACE_RGB565(238, 244, 238), false, 0.68f, 0.56f, true, 1.5f, -6.0f, 0.22f, 0.45f, 0.75f, 0.42f, FACE_RGB565(100, 206, 128)},
  {0x0000, 0xFFFF, 0x0000, 0xFFFF, true, 1.0f, 1.0f, false, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0x0000},
};
static uint8_t faceThemeIdx = FACE_THEME_MINT;
static inline const FaceTheme &faceTheme() { return FACE_THEMES[faceThemeIdx]; }

// ---- Look ----
#define FACE_GLOW_R        5.0f  // glow radius in buffer pixels (x2 on screen)
#define FACE_GLOW_STRENGTH 0.30f // 0..1 brightness of the glow halo

// ---- Speed ----
#define FACE_FRAME_MS      25    // target ~40 fps (actual rate is CPU-bound)
#define FACE_EASE          0.30f // how quickly expressions blend (0..1 per frame)
#define FACE_LOOK_FAST     0.45f // gaze speed for quick darts
#define FACE_LOOK_SLOW     0.12f // gaze speed for slow drifts
#define FACE_MORPH_STEP    0.30f // eye shape change speed (per frame)
#define FACE_NEUTRAL_MIN_MS 30000 // after each other expression, rest on neutral this long (random in range)
#define FACE_NEUTRAL_MAX_MS 30000

// ---- Layout in the 160x86 render buffer (screen = 2x) ----
#define FACE_W 160
#define FACE_H 86
#define FACE_SCREEN_W (FACE_W * 2)
#define FACE_SCREEN_H (FACE_H * 2)
#define FACE_EYE_LX    46    // left eye centre x
#define FACE_EYE_RX    114   // right eye centre x
#define FACE_EYE_Y     35    // eye centre y
#define FACE_MOUTH_X   80    // mouth centre x
#define FACE_MOUTH_Y   64    // mouth centre y
#define FACE_LOOK_X    14.0f // max eye travel left/right (wide screen, more room)
#define FACE_LOOK_Y    6.0f  // max eye travel up/down

enum FaceShape : uint8_t
{
  SHAPE_PILL,    // normal rounded eye (also dots and flat lines, via size)
  SHAPE_ARC,     // happy ^
  SHAPE_HEART,
  SHAPE_CHEVRON, // > <  (laughing squint)
  SHAPE_SPIRAL,  // dizzy
  SHAPE_STAR,
  SHAPE_SQUINT,  // eye squeezed shut (silly face)
  SHAPE_CLOSED,  // eyes gently shut, a soft U curve (asleep)
};

// The numeric part of an expression. All floats so we can glide smoothly
// from one expression to the next.
struct FaceParams
{
  float eyeW, eyeH;     // pill eye size
  float scaleL, scaleR; // per-eye height multiplier
  float lidTop;         // 0..1, top lid coverage (sleepy)
  float lidSlant;       // >0 sad (outer corners drop), <0 angry (inner drop)
  float mouthW;         // mouth width
  float mouthThick;     // line thickness
  float mouthCurve;     // >0 smile, <0 frown
  float mouthOpen;      // 0..1 open amount
  float mouthOpenUp;    // 0 = opens downward (D grin), 0.5 = both ways ("oh")
  float mouthTilt;      // pixels of tilt end to end (smirk)
  float mouthShift;     // move the mouth sideways (whistle)
  float mouthWave;      // wobbly mouth amplitude
  // Extras (MINT details; all 0 for the original expressions)
  float brows;          // flat lines above/below the eyes (gritting)
  float grit;           // clenched teeth: pinched middle, teeth across, line between rows
  float tongue;         // light tongue at the bottom of an open mouth
  float teethBot;       // bottom row of teeth
  float teethOff;       // 1 = no top teeth on a grin
  float shiver;         // zigzag tremble marks under the eyes
};

struct FaceExprDef
{
  FaceParams p;
  FaceShape shapeL, shapeR;
};

enum FaceExpr
{
  EXPR_NEUTRAL,
  EXPR_SMILE,
  EXPR_HAPPY,     // ^ ^ eyes + D grin
  EXPR_CONTENT,   // ^ ^ eyes + small smile
  EXPR_SURPRISED,
  EXPR_SMIRK,
  EXPR_SAD,
  EXPR_SLEEPY,
  EXPR_WINK,
  EXPR_LOVE,      // heart eyes
  EXPR_LAUGH,     // > < eyes + big grin
  EXPR_DIZZY,     // spinning spiral eyes
  EXPR_MEH,       // - - eyes
  EXPR_ANGRY,
  EXPR_SHOCKED,   // tiny dot eyes + big O
  EXPR_WHISTLE,
  EXPR_SKEPTICAL,
  EXPR_CRY,       // sad + falling tears
  EXPR_NERVOUS,   // darting eyes + wobbly mouth
  EXPR_EXCITED,   // star eyes
  EXPR_SILLY,     // one eye squeezed shut, tilted "oh" with tongue
  EXPR_DELIGHT,   // ^ ^ eyes + dome mouth
  EXPR_GRIN,      // dot eyes + open grin with tongue, no teeth
  EXPR_CHEER,     // dot eyes + open mouth, top and bottom teeth
  EXPR_SCARED,    // tall eyes, tremble marks, arched mouth
  EXPR_ASLEEP,    // eyes shut, small breathing mouth, floating Zzz (bedtime; never picked at random)
  EXPR_HORROR,    // "D:" - the whole screen becomes a giant sideways D: emoticon (drawn by faceDrawHorror)
  EXPR_COUNT
};

// clang-format off
//                     eyeW eyeH  sL    sR    lidT   slant  mW  thick curve  open  up    tilt shift wave
static const FaceExprDef FACE_EXPRESSIONS[EXPR_COUNT] = {
  /* NEUTRAL   */ {{16, 22, 1.0f, 1.0f, 0.12f, 0.0f,  26, 3, 0.25f, 0.0f, 0.0f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* SMILE     */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  22, 4, 1.0f,  0.0f, 0.0f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* HAPPY     */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  22, 3, 0.0f,  1.0f, 0.0f, 0,  0,  0}, SHAPE_ARC,     SHAPE_ARC},
  /* CONTENT   */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  16, 3, 1.4f,  0.0f, 0.0f, 0,  0,  0}, SHAPE_ARC,     SHAPE_ARC},
  /* SURPRISED */ {{18, 28, 1.0f, 1.0f, 0.0f,  0.0f,  12, 3, 0.0f,  1.0f, 0.5f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* SMIRK     */ {{16, 24, 1.0f, 0.75f,0.1f, -0.3f,  16, 4, 0.5f,  0.0f, 0.0f, -6, 2,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* SAD       */ {{15, 22, 1.0f, 1.0f, 0.05f, 0.5f,  16, 4, -0.9f, 0.0f, 0.0f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* SLEEPY    */ {{16, 24, 1.0f, 1.0f, 0.55f, 0.0f,  10, 3, 0.0f,  0.3f, 0.5f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* WINK      */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  22, 4, 1.0f,  0.0f, 0.0f, 0,  0,  0}, SHAPE_PILL,    SHAPE_ARC},
  /* LOVE      */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  20, 4, 1.0f,  0.0f, 0.0f, 0,  0,  0}, SHAPE_HEART,   SHAPE_HEART},
  /* LAUGH     */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  26, 3, 0.0f,  1.0f, 0.0f, 0,  0,  0}, SHAPE_CHEVRON, SHAPE_CHEVRON},
  /* DIZZY     */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  20, 3, 0.0f,  0.0f, 0.0f, 0,  0,  1.6f}, SHAPE_SPIRAL, SHAPE_SPIRAL},
  /* MEH       */ {{16, 22, 1.0f, 1.0f, 0.15f, 0.0f,  18, 3, -0.15f,0.0f, 0.0f, 1,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* ANGRY     */ {{16, 16, 1.0f, 1.0f, 0.0f,  0.0f,  28, 3, -0.4f, 0.95f,0.0f, 0,  0,  0,  1, 1, 0, 0, 0, 0}, SHAPE_PILL, SHAPE_PILL},
  /* SHOCKED   */ {{9,  9,  1.0f, 1.0f, 0.0f,  0.0f,  13, 3, 0.0f,  1.1f, 0.5f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* WHISTLE   */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  7,  3, 0.0f,  0.55f,0.5f, 0,  9,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* SKEPTICAL */ {{16, 24, 1.0f, 0.5f, 0.0f,  0.0f,  14, 4, 0.0f,  0.0f, 0.0f, 5,  4,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* CRY       */ {{15, 22, 1.0f, 1.0f, 0.05f, 0.5f,  16, 4, -0.8f, 0.0f, 0.0f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
  /* NERVOUS   */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  20, 3, 0.0f,  0.0f, 0.0f, 0,  0,  1.1f}, SHAPE_PILL,  SHAPE_PILL},
  /* EXCITED   */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  22, 3, 0.0f,  1.0f, 0.0f, 0,  0,  0}, SHAPE_STAR,    SHAPE_STAR},
  //                  ... extras:                                                         brows grit tongue tBot tOff shiver
  /* SILLY     */ {{16, 28, 1.0f, 1.0f, 0.0f,  0.0f,  11, 3, 0.0f,  1.0f, 0.5f, -10, 3,  0,  0, 0, 1, 0, 0, 0}, SHAPE_PILL,  SHAPE_SQUINT},
  /* DELIGHT   */ {{16, 24, 1.0f, 1.0f, 0.0f,  0.0f,  26, 3, 0.0f,  0.85f,1.0f, 0,  0,  0}, SHAPE_ARC,     SHAPE_ARC},
  /* GRIN      */ {{16, 20, 1.0f, 1.0f, 0.0f,  0.0f,  22, 3, 0.0f,  0.7f, 0.0f, 0,  0,  0,  0, 0, 1, 0, 1, 0}, SHAPE_PILL,  SHAPE_PILL},
  /* CHEER     */ {{16, 22, 1.0f, 1.0f, 0.0f,  0.0f,  18, 3, -0.2f, 1.15f,0.0f, 0,  0,  0,  0, 0, 1, 1, 0, 0}, SHAPE_PILL,  SHAPE_PILL},
  /* SCARED    */ {{16, 34, 1.0f, 1.0f, 0.0f,  0.0f,  22, 7, -2.2f, 0.45f, 0.0f, 0,  2,  0,  0, 0, 0, 0, 0, 1}, SHAPE_PILL,  SHAPE_PILL},
  /* ASLEEP    */ {{16, 22, 1.0f, 1.0f, 0.0f,  0.0f,  8,  3, 0.0f,  0.25f, 0.5f, 0,  0,  0}, SHAPE_CLOSED,  SHAPE_CLOSED},
  // HORROR is drawn by faceDrawHorror; these params only matter for gliding out of it (like SHOCKED)
  /* HORROR    */ {{9,  9,  1.0f, 1.0f, 0.0f,  0.0f,  13, 3, 0.0f,  1.1f, 0.5f, 0,  0,  0}, SHAPE_PILL,    SHAPE_PILL},
};

// How long each expression is held (min, max) in ms.
static const uint16_t FACE_HOLD_MS[EXPR_COUNT][2] = {
  {1800, 3500}, // neutral
  {1500, 2800}, // smile
  {1300, 2200}, // happy
  {1300, 2200}, // content
  { 700, 1100}, // surprised
  {1200, 2000}, // smirk
  {1300, 2200}, // sad
  {1500, 2500}, // sleepy
  { 600,  900}, // wink
  {1500, 2500}, // love
  {1300, 2000}, // laugh
  {1500, 2300}, // dizzy
  {1300, 2200}, // meh
  {1200, 1800}, // angry
  { 700, 1100}, // shocked
  {1800, 2800}, // whistle
  {1300, 2000}, // skeptical
  {1800, 2800}, // cry
  {1300, 2000}, // nervous
  {1300, 2000}, // excited
  {1200, 2000}, // silly
  {1300, 2200}, // delight
  {1500, 2600}, // grin
  {1300, 2200}, // cheer
  {1200, 1900}, // scared
  {60000, 60000}, // asleep (held by faceSetAsleep, not by this)
  {1300, 2000}, // horror D:
};

// Rough likelihood of each expression being picked next.
static const uint8_t FACE_WEIGHTS[EXPR_COUNT] = {
  5, // neutral
  5, // smile
  4, // happy
  3, // content
  2, // surprised
  2, // smirk
  1, // sad
  1, // sleepy
  2, // wink
  3, // love
  3, // laugh
  1, // dizzy
  2, // meh
  1, // angry
  1, // shocked
  2, // whistle
  2, // skeptical
  1, // cry
  1, // nervous
  2, // excited
  3, // silly
  3, // delight
  4, // grin
  3, // cheer
  1, // scared
  0, // asleep: only at bedtime
  1, // horror D:
};
// clang-format on

// Per-frame coverage buffer (0..255), turned into colours at the end of a frame.
static uint8_t faceAlpha[FACE_W * FACE_H];
static uint16_t faceLut[256];
static uint32_t faceNow;            // current time, for animated details
static FaceExpr faceCurrent = EXPR_NEUTRAL;
// Bounding box of non-zero coverage this frame (buffer pixels), for partial upscale/flush
static int faceMinX, faceMinY, faceMaxX, faceMaxY;
// Per-frame animation values, hoisted out of the per-pixel SDF code (soft-float sinf is slow)
static float faceHeartPulse = 1.0f, faceStarPulse = 1.0f, faceSpin = 0.0f;

static inline float faceLerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float faceClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float faceLen(float x, float y) { return sqrtf(x * x + y * y); }

static void faceBlend(FaceParams &c, const FaceParams &t, float k)
{
  float *a = (float *)&c;
  const float *b = (const float *)&t;
  for (size_t i = 0; i < sizeof(FaceParams) / sizeof(float); i++)
    a[i] = faceLerp(a[i], b[i], k);
}

// ---- Talking: mouth shapes for groups of sounds (visemes) ----
// Each one replaces only the mouth part of the current expression, so the eyes keep their mood.
enum FaceViseme
{
  VIS_REST, // closed, slight smile (spaces, end of a sentence)
  VIS_AEI,  // wide open, teeth top and bottom
  VIS_E,    // wide, teeth showing
  VIS_O,    // small round "oh"
  VIS_U,    // rounder, a bit wider than O
  VIS_QW,   // pursed
  VIS_L,    // open, tongue up
  VIS_N,    // teeth together, wide
  VIS_TH,   // half open, tongue
  VIS_CDG,  // most consonants: mid open, teeth
  VIS_BMP,  // lips closed
  VIS_FV,   // nearly closed, top teeth on the lip
  VIS_CH,   // teeth together, lips forward
  VIS_COUNT
};
struct FaceMouthShape { float mW, thick, curve, open, up, teethBot, tongue, teethOff; };
// clang-format off
static const FaceMouthShape FACE_VISEMES[VIS_COUNT] = {
  //            mW  thick curve  open  up    tBot tongue tOff
  /* REST */ {18, 3, 0.35f, 0.0f,  0.0f, 0.0f, 0.0f, 0},
  /* AEI  */ {20, 3, 0.0f,  0.80f, 0.2f, 0.7f, 0.6f, 0},
  /* E    */ {22, 3, 0.0f,  0.45f, 0.0f, 0.8f, 0.0f, 0},
  /* O    */ {10, 3, 0.0f,  0.80f, 0.5f, 0.0f, 0.3f, 0},
  /* U    */ {12, 3, 0.0f,  0.65f, 0.4f, 0.0f, 0.6f, 0},
  /* QW   */ {9,  3, 0.0f,  0.35f, 0.5f, 0.0f, 0.0f, 0},
  /* L    */ {20, 3, 0.0f,  0.60f, 0.1f, 0.5f, 1.0f, 0},
  /* N    */ {22, 3, 0.1f,  0.35f, 0.0f, 1.0f, 0.0f, 0},
  /* TH   */ {18, 3, 0.0f,  0.40f, 0.2f, 0.0f, 1.0f, 0},
  /* CDG  */ {20, 3, 0.0f,  0.50f, 0.15f,0.8f, 0.4f, 0},
  /* BMP  */ {16, 3, 0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0},
  /* FV   */ {20, 3, 0.0f,  0.28f, 0.0f, 0.0f, 0.0f, 0},
  /* CH   */ {16, 3, 0.0f,  0.38f, 0.1f, 1.0f, 0.0f, 0},
};
// clang-format on
static int8_t faceViseme = -1; // -1 = not talking
static float faceMouthMod = -1.0f; // 0..1 = scale the open mouth by this (follows a sound); -1 = off
void faceMouthFollow(float v) { faceMouthMod = v; }
void faceSay(int v) { faceViseme = (v >= 0 && v < VIS_COUNT) ? v : -1; }
bool faceTalking() { return faceViseme >= 0; }

static FaceExpr facePickNext(FaceExpr current)
{
  int total = 0;
  for (int i = 0; i < EXPR_COUNT; i++)
    if (i != current)
      total += FACE_WEIGHTS[i];

  int r = random(total);
  for (int i = 0; i < EXPR_COUNT; i++)
  {
    if (i == current)
      continue;
    if (r < FACE_WEIGHTS[i])
      return (FaceExpr)i;
    r -= FACE_WEIGHTS[i];
  }
  return EXPR_NEUTRAL;
}

// Distance -> coverage: solid inside, 1px anti-aliased edge. The glow is
// added afterwards by faceGlowPass() (an integer blur), which is far cheaper
// than evaluating the distance field across the whole halo on a CPU without FPU.
static inline uint8_t faceCoverage(float d)
{
  if (d >= 0.5f)
    return 0;
  if (d <= -0.5f)
    return 255;
  return (uint8_t)((0.5f - d) * 255.0f);
}

// Mouth inside and teeth coverage (MINT theme only)
static uint8_t faceFill[FACE_W * FACE_H], faceTeeth[FACE_W * FACE_H], faceTongue[FACE_W * FACE_H];
static bool faceHasDetail = false; // any fill/teeth this frame

static inline void faceBBox(int x, int y)
{
  if (x < faceMinX) faceMinX = x;
  if (x > faceMaxX) faceMaxX = x;
  if (y < faceMinY) faceMinY = y;
  if (y > faceMaxY) faceMaxY = y;
}

static inline void facePlot4(int x, int y, uint8_t ink, uint8_t fill, uint8_t teeth, uint8_t tongue)
{
  if ((unsigned)x >= FACE_W || (unsigned)y >= FACE_H || !(ink | fill | teeth | tongue))
    return;
  int i = y * FACE_W + x;
  if (ink > faceAlpha[i]) faceAlpha[i] = ink;
  if (fill > faceFill[i]) faceFill[i] = fill;
  if (teeth > faceTeeth[i]) faceTeeth[i] = teeth;
  if (tongue > faceTongue[i]) faceTongue[i] = tongue;
  if (fill | teeth | tongue) faceHasDetail = true;
  faceBBox(x, y);
}

static inline void facePlot(int x, int y, float d)
{
  if ((unsigned)x >= FACE_W || (unsigned)y >= FACE_H)
    return;
  uint8_t a = faceCoverage(d);
  if (!a)
    return;
  uint8_t &dst = faceAlpha[y * FACE_W + x];
  if (a > dst)
    dst = a;
  if (x < faceMinX) faceMinX = x;
  if (x > faceMaxX) faceMaxX = x;
  if (y < faceMinY) faceMinY = y;
  if (y > faceMaxY) faceMaxY = y;
}

// ---------------------------------------------------------------------------
// Shape SDFs (most adapted from Inigo Quilez's 2D distance functions)
// ---------------------------------------------------------------------------

static inline float faceSdRoundBox(float px, float py, float bx, float by, float r)
{
  float qx = fabsf(px) - bx + r;
  float qy = fabsf(py) - by + r;
  float mx = fmaxf(qx, 0.0f), my = fmaxf(qy, 0.0f);
  return faceLen(mx, my) + fminf(fmaxf(qx, qy), 0.0f) - r;
}

// Arc around +y with half-aperture (sn, cs), radius ra, half thickness rb
static inline float faceSdArc(float px, float py, float sn, float cs, float ra, float rb)
{
  px = fabsf(px);
  if (cs * px > sn * py)
    return faceLen(px - sn * ra, py - cs * ra) - rb;
  return fabsf(faceLen(px, py) - ra) - rb;
}

static inline float faceSdSegment(float px, float py, float ax, float ay, float bx, float by)
{
  float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
  float h = faceClamp((pax * bax + pay * bay) / (bax * bax + bay * bay), 0.0f, 1.0f);
  return faceLen(pax - bax * h, pay - bay * h);
}

// Heart, y up, tip at origin, about 1.1 tall
static inline float faceSdHeart(float px, float py)
{
  px = fabsf(px);
  if (py + px > 1.0f)
    return faceLen(px - 0.25f, py - 0.75f) - 0.35355f;
  float m = 0.5f * fmaxf(px + py, 0.0f);
  float d1 = (px) * (px) + (py - 1.0f) * (py - 1.0f);
  float d2 = (px - m) * (px - m) + (py - m) * (py - m);
  return sqrtf(fminf(d1, d2)) * (px - py > 0 ? 1.0f : -1.0f);
}

// Five-pointed star, y up, outer radius r, inner ratio rf
static inline float faceSdStar5(float px, float py, float r, float rf)
{
  const float k1x = 0.809016994f, k1y = -0.587785252f;
  const float k2x = -k1x, k2y = k1y;
  px = fabsf(px);
  float d = fmaxf(k1x * px + k1y * py, 0.0f);
  px -= 2.0f * d * k1x;
  py -= 2.0f * d * k1y;
  d = fmaxf(k2x * px + k2y * py, 0.0f);
  px -= 2.0f * d * k2x;
  py -= 2.0f * d * k2y;
  px = fabsf(px);
  py -= r;
  float bax = rf * -k1y, bay = rf * k1x - 1.0f;
  float h = faceClamp((px * bax + py * bay) / (bax * bax + bay * bay), 0.0f, r);
  float s = (py * bax - px * bay) > 0 ? 1.0f : -1.0f;
  return faceLen(px - bax * h, py - bay * h) * s;
}

// Teardrop, y up, bottom circle radius r1 at origin, top radius r2 at height h
static inline float faceSdTear(float px, float py, float r1, float r2, float h)
{
  px = fabsf(px);
  float b = (r1 - r2) / h;
  float a = sqrtf(1.0f - b * b);
  float k = -b * px + a * py;
  if (k < 0.0f)
    return faceLen(px, py) - r1;
  if (k > a * h)
    return faceLen(px, py - h) - r2;
  return a * px + b * py - r1;
}

// ---------------------------------------------------------------------------
// Eyes
// ---------------------------------------------------------------------------

// Distance to one eye shape. px/py are relative to the eye centre (y down),
// sy squashes the shape vertically (blinks and shape changes).
static float faceEyeDist(FaceShape shape, float px, float py, const FaceParams &p,
                         float sy, bool isLeft)
{
  switch (shape)
  {
  case SHAPE_ARC:
  {
    const float ra = 10.0f * faceTheme().arcSize, rb = 2.6f * faceTheme().lineW, ap = 1.75f; // ~200 degree sweep
    float ay = -(py / sy - 4.0f);                    // centre sits a little low
    return faceSdArc(px, ay, sinf(ap), cosf(ap), ra, rb) * fminf(sy, 1.0f);
  }
  case SHAPE_HEART:
  {
    float s = 22.0f * faceHeartPulse; // heartbeat
    float hy = (-py / sy) / s + 0.55f;
    return faceSdHeart(px / s, hy) * s * fminf(sy, 1.0f);
  }
  case SHAPE_STAR:
  {
    return (faceSdStar5(px, -py / sy, 11.0f * faceStarPulse, 0.5f) - 1.2f) * fminf(sy, 1.0f);
  }
  case SHAPE_SQUINT:
  {
    // squeezed-shut eye: a curved lid line with a smaller crease above it
    float qy = py / sy, rb = 2.6f * faceTheme().lineW * 0.85f;
    float d1 = faceSdArc(px, qy + 5.0f, sinf(1.0f), cosf(1.0f), 9.0f, rb);
    float d2 = faceSdArc(px, qy + 7.0f, sinf(0.8f), cosf(0.8f), 7.0f, rb * 0.8f);
    return fminf(d1, d2) * fminf(sy, 1.0f);
  }
  case SHAPE_CLOSED:
  {
    // a shallow U: bottom of a radius-9 circle whose centre sits 6 px above the eye centre
    float qy = py / sy + 6.0f, rb = 2.6f * faceTheme().lineW;
    return faceSdArc(px, qy, sinf(0.9f), cosf(0.9f), 9.0f, rb) * fminf(sy, 1.0f);
  }
  case SHAPE_CHEVRON:
  {
    float dir = isLeft ? 1.0f : -1.0f; // left eye ">", right eye "<"
    float qy = py / sy;
    float d = fminf(faceSdSegment(px, qy, -6.0f * dir, -8.0f, 6.0f * dir, 0.0f),
                    faceSdSegment(px, qy, 6.0f * dir, 0.0f, -6.0f * dir, 8.0f));
    return (d - 2.6f * faceTheme().lineW) * fminf(sy, 1.0f);
  }
  case SHAPE_SPIRAL:
  {
    const float spacing = 4.5f, rb = 1.3f, R = 11.0f;
    float qy = py / sy;
    float r = faceLen(px, qy);
    float spin = faceSpin * (isLeft ? 1.0f : -1.0f);
    float a = atan2f(qy, px * (isLeft ? 1.0f : -1.0f)) + spin;
    float v = r - spacing * (a / (2.0f * PI));
    float d = fabsf(v - spacing * roundf(v / spacing)) - rb;
    return fmaxf(d, r - R) * fminf(sy, 1.0f);
  }
  case SHAPE_PILL:
  default:
  {
    float bx = p.eyeW * 0.5f;
    float by = fmaxf(p.eyeH * 0.5f * sy, 1.5f);
    float rr = fminf(bx, by) * 0.9f;
    return faceSdRoundBox(px, py, bx, by, rr);
  }
  }
}

// Draw one eye, including lids.
static void faceDrawEye(float cx, float cy, const FaceParams &p, FaceShape shape,
                        float sy, bool isLeft)
{
  // Copy everything the per-pixel code needs into locals: writes to the
  // (uint8_t) coverage buffer may alias anything, so the compiler won't hoist.
  FaceParams pp = p;
  if (shape == SHAPE_PILL)
  {
    pp.eyeW *= faceTheme().eyeScaleW;
    pp.eyeH *= faceTheme().eyeScaleH;
  }
  bool lids = (shape == SHAPE_PILL) && (pp.lidTop > 0.01f || fabsf(pp.lidSlant) > 0.01f);
  float bx = pp.eyeW * 0.5f;
  float eyeTop = cy - pp.eyeH * 0.5f * sy;
  float lidY = eyeTop + pp.eyeH * sy * pp.lidTop;
  float slant2 = fabsf(pp.lidSlant) * pp.eyeH * sy; // slant * 2
  float side = isLeft ? 1.0f : -1.0f;
  bool sadLid = pp.lidSlant > 0;
  float invBx = 1.0f / bx;
  float pby = fmaxf(pp.eyeH * 0.5f * sy, 1.5f);
  float prr = fminf(bx, pby) * 0.9f;

  auto dist = [&](float px, float py) -> float {
    float d = (shape == SHAPE_PILL) ? faceSdRoundBox(px, py, bx, pby, prr)
                                    : faceEyeDist(shape, px, py, pp, sy, isLeft);
    if (lids)
    {
      // u = -1 at the outer edge, +1 at the inner edge
      float u = faceClamp(px * invBx, -1.0f, 1.0f) * side;
      // w = 1 where the lid drops most: outer edge when sad, inner edge when angry
      float w = sadLid ? (1.0f - u) * 0.5f : (1.0f + u) * 0.5f;
      d = fmaxf(d, lidY + slant2 * w - (py + cy));
    }
    return d;
  };

  // Tight bounds per shape: half-extent of the shape (hx, hy before vertical
  // squash) plus the 1px edge. Squashed shapes scale their distance by sy,
  // which stretches the edge, so widen the margin to match.
  float hx, hy;
  switch (shape)
  {
  case SHAPE_ARC:     hx = 12.6f; hy = 16.6f; break;
  case SHAPE_HEART:   hx = 0.61f * 22.0f * faceHeartPulse; hy = 0.57f * 22.0f * faceHeartPulse; break;
  case SHAPE_STAR:    hx = hy = 11.0f * faceStarPulse + 1.2f; break;
  case SHAPE_CHEVRON: hx = 8.6f; hy = 10.6f; break;
  case SHAPE_SQUINT:  hx = 9.0f; hy = 6.0f; break;
  case SHAPE_CLOSED:  hx = 10.0f; hy = 6.0f; break;
  case SHAPE_SPIRAL:  hx = hy = 11.0f; break;
  case SHAPE_PILL:
  default:            hx = bx; hy = pby / fmaxf(sy, 0.01f); break;
  }
  float margin = (shape == SHAPE_PILL) ? 2.0f : 2.0f / fmaxf(fminf(sy, 1.0f), 0.1f);
  const float extMax = 17 + FACE_GLOW_R; // the original fixed box
  float ex = fminf(hx + margin, extMax);
  float ey = fminf(hy * sy + margin, extMax);
  int x0 = max((int)(cx - ex), 0), x1 = min((int)(cx + ex), FACE_W - 1);
  int y0 = max((int)(cy - ey), 0), y1 = min((int)(cy + ey), FACE_H - 1);

  if (shape == SHAPE_SPIRAL) // not a true distance field near the centre: no block culling
  {
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        facePlot(x, y, dist(x + 0.5f - cx, y + 0.5f - cy));
    return;
  }

  // 2x2 blocks: the distance at the block centre bounds the distance at its
  // four pixel centres (0.71px away), so whole blocks can be skipped or filled.
  const float cull = 1.25f; // 0.5 edge + 0.71 + a little slack
  for (int y = y0; y <= y1; y += 2)
  {
    float py = y + 1.0f - cy;
    for (int x = x0; x <= x1; x += 2)
    {
      float px = x + 1.0f - cx;
      float d = dist(px, py);
      if (d >= cull)
        continue;
      if (d <= -cull)
      {
        facePlot(x, y, -1.0f);
        facePlot(x + 1, y, -1.0f);
        facePlot(x, y + 1, -1.0f);
        facePlot(x + 1, y + 1, -1.0f);
        continue;
      }
      facePlot(x, y, dist(px - 0.5f, py - 0.5f));
      facePlot(x + 1, y, dist(px + 0.5f, py - 0.5f));
      facePlot(x, y + 1, dist(px - 0.5f, py + 0.5f));
      facePlot(x + 1, y + 1, dist(px + 0.5f, py + 0.5f));
    }
  }

  // Flat lines hugging the eye top and bottom (clenched, gritting look)
  if (shape == SHAPE_PILL && pp.brows > 0.05f)
  {
    float w = 0.75f * pp.brows, len = bx * 1.35f;
    float ty = -pby - 2.2f, by2 = pby + 2.2f, tilt = 1.2f * side; // top line dips toward the nose
    int xa = max((int)(cx - len - 2), 0), xb = min((int)(cx + len + 2), FACE_W - 1);
    int ya = max((int)(cy + ty - 4), 0), yb = min((int)(cy + by2 + 3), FACE_H - 1);
    for (int y = ya; y <= yb; y++)
      for (int x = xa; x <= xb; x++)
      {
        float px = x + 0.5f - cx, py = y + 0.5f - cy;
        float d = fminf(faceSdSegment(px, py, -len, ty - tilt, len, ty + tilt),
                        faceSdSegment(px, py, -len * 0.8f, by2, len * 0.8f, by2));
        facePlot(x, y, d - w);
      }
  }

  // Zigzag tremble marks under the eye (scared)
  if (pp.shiver > 0.05f)
  {
    float zx = cx - side * 3.0f, zy = cy + pby + 7.0f;
    float j = ((faceNow / 70) & 1) ? 0.6f : -0.6f; // quiver
    static const float zz[5][2] = {{-6, 1.5f}, {-3, -1.5f}, {0, 1.5f}, {3, -1.5f}, {6, 1.5f}};
    float w = 0.65f * pp.shiver;
    int xa = max((int)(zx - 8), 0), xb = min((int)(zx + 8), FACE_W - 1);
    int ya = max((int)(zy - 4), 0), yb = min((int)(zy + 4), FACE_H - 1);
    for (int y = ya; y <= yb; y++)
      for (int x = xa; x <= xb; x++)
      {
        float px = x + 0.5f - zx - j, py = y + 0.5f - zy;
        float d = 1e9f;
        for (int k = 0; k < 4; k++)
          d = fminf(d, faceSdSegment(px, py, zz[k][0], zz[k][1], zz[k + 1][0], zz[k + 1][1]));
        facePlot(x, y, d - w);
      }
  }
}

// A tear that rolls down from under the eye and repeats.
static void faceDrawTear(float cx, float cy, uint32_t offset)
{
  const uint32_t period = 1100;
  float t = (float)((faceNow + offset) % period) / period; // 0..1
  float ty = cy + 10.0f + t * t * 34.0f;                     // accelerates
  float grow = faceClamp(t * 4.0f, 0.2f, 1.0f);              // swells as it forms

  for (int y = (int)ty - 8; y <= (int)ty + 5; y++)
    for (int x = (int)cx - 5; x <= (int)cx + 5; x++)
    {
      float px = x + 0.5f - cx, py = -(y + 0.5f - ty);
      facePlot(x, y, faceSdTear(px / grow, py / grow, 2.8f, 0.6f, 5.5f) * grow);
    }
}

// Three "z" letters that rise from beside the right eye, grow and fade, one after another (asleep).
static void faceDrawZzz(float ex, float ey)
{
  const uint32_t period = 3600;
  for (int k = 0; k < 3; k++)
  {
    float t = (float)((faceNow + k * period / 3) % period) / period; // 0..1 through its rise
    float s = 1.8f + t * 2.8f;                                          // half size
    float cx = ex + 10.0f + t * 30.0f, cy = ey - 4.0f - t * 27.0f;
    float fade = t < 0.15f ? t / 0.15f : (t > 0.7f ? (1.0f - t) / 0.3f : 1.0f);
    float w = 0.55f + 0.25f * t; // stroke half-width
    int x0 = max((int)(cx - s - 2), 0), x1 = min((int)(cx + s + 2), FACE_W - 1);
    int y0 = max((int)(cy - s - 2), 0), y1 = min((int)(cy + s + 2), FACE_H - 1);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
      {
        float px = x + 0.5f - cx, py = y + 0.5f - cy;
        float d = fminf(fminf(faceSdSegment(px, py, -s, -s, s, -s), faceSdSegment(px, py, s, -s, -s, s)),
                        faceSdSegment(px, py, -s, s, s, s)) - w;
        uint8_t a = (uint8_t)(faceCoverage(d) * fade);
        if (!a) continue;
        uint8_t &dst = faceAlpha[y * FACE_W + x];
        if (a > dst) dst = a;
        faceBBox(x, y);
      }
  }
}

// "D:" horror face: a big outlined D (straight left side, round right side) and a colon of two
// square dots, like BMO's screen in the show. ox/oy: offset (gaze, tremble); s: pop-in scale.
// part 0 = the D, part 1 = the colon.
static void faceDrawHorror(int part, float ox, float oy, float s)
{
  const float cx = 66.0f + ox, cy = 43.0f + oy;
  if (part == 0)
  {
    const float bx = 26.0f * s, by = 27.0f * s, w = 4.2f * s; // half size, half stroke
    const float rl = 3.0f * s, rr = 25.0f * s;                 // corner radius: left square-ish, right round
    int x0 = max((int)(cx - bx - 2), 0), x1 = min((int)(cx + bx + 2), FACE_W - 1);
    int y0 = max((int)(cy - by - 2), 0), y1 = min((int)(cy + by + 2), FACE_H - 1);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
      {
        float px = x + 0.5f - cx, py = y + 0.5f - cy;
        float r = px > 0 ? rr : rl;
        float qx = fabsf(px) - bx + r, qy = fabsf(py) - by + r;
        float d = fminf(fmaxf(qx, qy), 0.0f) + faceLen(fmaxf(qx, 0.0f), fmaxf(qy, 0.0f)) - r; // outer outline
        facePlot(x, y, fabsf(d + w) - w);                                                   // ring inside it
      }
  }
  else
  {
    const float dx = cx + 50.0f * s, h = 4.6f * s;
    const float dys[2] = {cy - 11.0f * s, cy + 17.0f * s};
    for (int k = 0; k < 2; k++)
    {
      int x0 = max((int)(dx - h - 2), 0), x1 = min((int)(dx + h + 2), FACE_W - 1);
      int y0 = max((int)(dys[k] - h - 2), 0), y1 = min((int)(dys[k] + h + 2), FACE_H - 1);
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
          facePlot(x, y, faceSdRoundBox(x + 0.5f - dx, y + 0.5f - dys[k], h, h, 1.0f));
    }
  }
}

// ---------------------------------------------------------------------------
// Mouth: region between a top and bottom curve, with rounded ends.
// Distances are slope-corrected so edges stay crisp when the mouth bends.
// ---------------------------------------------------------------------------
static void faceDrawMouth(float cx, float cy, const FaceParams &p)
{
  const float ms = faceTheme().mouthScale;
  const float curveDepth = 5.0f * ms; // centre dip for a full smile
  const float openDepth = 11.0f * ms; // opening at full open

  cx += p.mouthShift * ms;
  cy += faceTheme().mouthDY;
  float half = fmaxf(p.mouthW * 0.5f * ms, 2.0f);
  // End rounding; "oh" mouths (opening both ways) get fully round ends
  // ("oh" = openUp 0.5 is the roundest; a dome, openUp 1, keeps tighter corners)
  float upR = 0.5f - fabsf(p.mouthOpenUp - 0.5f);
  float r = fminf(p.mouthThick * 0.5f + p.mouthOpen * (upR + faceTheme().mouthRound * (1.0f - p.mouthOpenUp)) * openDepth, half);
  float halfI = half - r;
  // Grinning (downward-opening) mouths get a smile curve on top
  float smileCurve = p.mouthCurve + faceTheme().openSmile * p.mouthOpen * faceClamp(1.0f - 2.0f * p.mouthOpenUp, 0.0f, 1.0f);
  float wavePhase = faceNow / 90.0f;
  bool wavy = fabsf(p.mouthWave) > 0.01f;

  // Open-mouth detail (MINT theme): dark outline ring, inside colour, teeth.
  // Fades in as the mouth opens so closed mouths stay a solid line.
  const float outline = 1.0f; // ring width in buffer px (x2 on screen)
  float detail = faceTheme().openMouthDetail ? faceClamp((p.mouthOpen - 0.15f) / 0.25f, 0.0f, 1.0f) : 0.0f;
  float teethAmt = faceClamp(1.0f - 2.0f * p.mouthOpenUp, 0.0f, 1.0f) * (1.0f - p.teethOff); // no teeth on "oh" mouths
  float grit = p.grit, tongueAmt = p.tongue, botAmt = p.teethBot;

  auto curves = [&](float x, float &top, float &bot) {
    float t = faceClamp(x / half, -1.0f, 1.0f);
    float bowP = 1.0f - t * t;           // parabola for smile/frown
    float bowC = sqrtf(fmaxf(bowP, 0));  // circle-ish for openings
    if (grit > 0.0f) bowC = faceLerp(bowC, 0.3f + 0.7f * t * t, grit); // clenched: pinched in the middle
    float open = p.mouthOpen * openDepth * bowC;
    top = cy + smileCurve * curveDepth * bowP + p.mouthTilt * 0.5f * t
          - open * p.mouthOpenUp - p.mouthThick * 0.5f
          + (wavy ? p.mouthWave * sinf(t * PI * 2.0f + wavePhase) : 0.0f);
    bot = top + p.mouthThick + open;
  };

  int x0 = max((int)(cx - half - 2), 0), x1 = min((int)(cx + half + 2), FACE_W - 1);
  int y0 = (int)(cy - 14 * ms - FACE_GLOW_R), y1 = (int)(cy + 18 * ms + FACE_GLOW_R);

  for (int x = x0; x <= x1; x++)
  {
    float lx = x + 0.5f - cx;
    float xc = faceClamp(lx, -halfI, halfI);

    float top, bot, t1, b1, t2, b2;
    curves(xc, top, bot);
    curves(xc - 0.5f, t1, b1);
    curves(xc + 0.5f, t2, b2);
    float kt = 1.0f / sqrtf(1.0f + (t2 - t1) * (t2 - t1)); // slope correction
    float kb = 1.0f / sqrtf(1.0f + (b2 - b1) * (b2 - b1));
    float topI = top + r, botI = bot - r;
    float dh = fabsf(lx) - halfI;
    // Bottom edge of the teeth: a band along the top, following the curve
    float inH = bot - top - 2.0f * outline;
    float teethY = top + outline + inH * 0.32f;
    // Bottom teeth band, and the tongue sitting just above it (or on the bottom)
    float botTeethY = bot - outline - inH * 0.24f * botAmt;
    float tt = faceClamp(lx / half, -1.0f, 1.0f);
    float tongueY = botTeethY - inH * 0.30f * sqrtf(fmaxf(1.0f - tt * tt * 1.4f, 0.0f));
    // Clenched teeth cover the middle; the green shows at the corners
    uint8_t gritBand = grit > 0.0f ? (uint8_t)(faceCoverage(fabsf(lx) - half * 0.64f) * grit) : 0;
    float midY = (top + bot) * 0.5f;

    // Only rows that can be within reach of the edge + glow (distances are
    // slope-scaled by kt/kb, so widen the margin by the same factor)
    float margin = (r + 2.0f) / fminf(kt, kb);
    int ya = (int)(fminf(topI, botI) - margin), yb = (int)(fmaxf(topI, botI) + margin);
    if (ya < y0) ya = y0;
    if (yb > y1) yb = y1;
    if (ya < 0) ya = 0;
    if (yb >= FACE_H) yb = FACE_H - 1;

    for (int y = ya; y <= yb; y++)
    {
      float py = y + 0.5f;
      float dv = fmaxf((topI - py) * kt, (py - botI) * kb);
      if (botI < topI) // thinner than 2r: distance to the centre line
        dv = fabsf(py - (topI + botI) * 0.5f) * fminf(kt, kb);
      float mx = fmaxf(dh, 0.0f), my = fmaxf(dv, 0.0f);
      float d = (mx == 0.0f) ? fmaxf(dh, dv) - r // within the straight part: no sqrt needed
                             : faceLen(mx, my) + fminf(fmaxf(dh, dv), 0.0f) - r;
      if (detail <= 0.0f)
      {
        facePlot(x, y, d);
        continue;
      }
      uint8_t outer = faceCoverage(d);
      uint8_t inner = (uint8_t)(faceCoverage(d + outline) * detail);
      uint8_t teeth = 0, tongue = 0, ink = outer - inner;
      if (inner)
      {
        if (teethAmt > 0.0f)
          teeth = (uint8_t)(min(inner, faceCoverage(py - teethY)) * teethAmt);
        if (botAmt > 0.0f)
          teeth = max(teeth, (uint8_t)(min(inner, faceCoverage(botTeethY - py)) * botAmt));
        if (tongueAmt > 0.0f && py > tongueY)
          tongue = (uint8_t)(min((uint8_t)min(inner, faceCoverage(tongueY - py)), faceCoverage(py - botTeethY)) * tongueAmt);
        if (gritBand)
        {
          teeth = max(teeth, min(inner, gritBand));
          ink = max(ink, (uint8_t)(min(min(inner, gritBand), faceCoverage(fabsf(py - midY) - 0.45f))));
        }
      }
      facePlot4(x, y, ink, inner, teeth, tongue);
    }
  }
}


// ---------------------------------------------------------------------------
// Animation state (was local to playFace() in the Micro-Macintosh version;
// split into update/render so the main loop stays non-blocking)
// ---------------------------------------------------------------------------

static FaceParams faceCur;
static FaceShape faceShownL = SHAPE_PILL, faceShownR = SHAPE_PILL;
static float faceMorphL = 1.0f, faceMorphR = 1.0f;
static float faceLookX = 0, faceLookY = 0, faceLookTX = 0, faceLookTY = 0;
static float faceLookSpeed = FACE_LOOK_FAST;
static uint32_t faceNextExprAt, faceNextLookAt, faceNextBlinkAt, faceBlinkStart;
static bool faceBlinking = false, faceDoubleBlink = false;
static const uint16_t FACE_BLINK_MS = 140;

// Values computed by faceUpdate() and consumed by faceRender()
static float faceEX, faceEY, faceSyL, faceSyR;
uint32_t faceUpscaleUs = 0, faceEyesUs = 0, faceMouthUs = 0, faceGlowUs = 0; // last frame's stage times (for stats)

static inline uint16_t faceMix565(uint16_t fg, uint16_t bg, uint8_t a)
{
  uint16_t r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (255 - a)) / 255;
  uint16_t g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (255 - a)) / 255;
  uint16_t b = ((fg & 31) * a + (bg & 31) * (255 - a)) / 255;
  return (r << 11) | (g << 5) | b;
}

static void faceSetExpr(FaceExpr e, uint32_t now)
{
  faceCurrent = e;
  faceNextExprAt = now + random(FACE_HOLD_MS[e][0], FACE_HOLD_MS[e][1]);
  faceNextLookAt = now; // let the gaze react straight away
}

FaceExpr faceExpression() { return faceCurrent; }

// Bedtime: hold the asleep face (no random changes) until woken.
static bool faceAsleep = false;
void faceSetAsleep(bool a)
{
  faceAsleep = a;
  uint32_t now = millis();
  faceSetExpr(a ? EXPR_ASLEEP : EXPR_NEUTRAL, now);
  if (!a) faceNextExprAt = now + random(FACE_NEUTRAL_MIN_MS, FACE_NEUTRAL_MAX_MS + 1);
}

static bool faceFullRedraw = true; // next faceRender() rewrites the whole screen

// Switch colour theme (takes effect on the next frame, whole screen redrawn).
void faceSetTheme(uint8_t idx)
{
  faceThemeIdx = idx % FACE_THEME_COUNT;
  const FaceTheme &t = faceTheme();
  for (int i = 0; i < 256; i++)
    faceLut[i] = faceMix565(t.ink, t.bg, i);
  faceFullRedraw = true;
}
uint8_t faceThemeIndex() { return faceThemeIdx; }
uint16_t faceBackground() { return faceTheme().bg; }

void faceBegin()
{
  faceSetTheme(faceThemeIdx);
  randomSeed(esp_random());
  uint32_t now = millis();
  faceCurrent = EXPR_NEUTRAL;
  faceCur = FACE_EXPRESSIONS[EXPR_NEUTRAL].p;
  faceNextExprAt = now + random(FACE_NEUTRAL_MIN_MS, FACE_NEUTRAL_MAX_MS + 1); // start on neutral too
  faceNextLookAt = now + random(400, 1200);
  faceNextBlinkAt = now + random(1500, 4000);
}

// Jump to a specific expression (e.g. from serial) or a random fun reaction.
void faceShow(FaceExpr e) { faceSetExpr(e, millis()); }
void facePoke()
{
  static const FaceExpr reactions[] = {EXPR_SURPRISED, EXPR_LAUGH, EXPR_LOVE, EXPR_HAPPY,
                                       EXPR_EXCITED, EXPR_DIZZY, EXPR_WINK, EXPR_SHOCKED,
                                       EXPR_SILLY, EXPR_CHEER, EXPR_SCARED, EXPR_DELIGHT};
  FaceExpr e;
  do
    e = reactions[random(sizeof(reactions) / sizeof(reactions[0]))];
  while (e == faceCurrent);
  faceShow(e);
}

void faceUpdate(uint32_t now)
{
  faceNow = now;
  FaceExpr expr = faceCurrent;

  // ---- Pick a new expression (held while talking) ----
  if ((faceViseme >= 0 || faceAsleep) && (int32_t)(now - faceNextExprAt) >= 0)
    faceNextExprAt = now + 500;
  if ((int32_t)(now - faceNextExprAt) >= 0)
  {
    // Neutral is the resting face: every other expression goes back to neutral for a
    // while (FACE_NEUTRAL_MS), then a random one comes next.
    if (expr != EXPR_NEUTRAL)
    {
      faceSetExpr(EXPR_NEUTRAL, now);
      faceNextExprAt = now + random(FACE_NEUTRAL_MIN_MS, FACE_NEUTRAL_MAX_MS + 1);
    }
    else
      faceSetExpr(facePickNext(expr), now);
  }

  // ---- Gaze ----
  if ((int32_t)(now - faceNextLookAt) >= 0)
  {
    uint32_t wait = random(500, 1800);
    faceLookSpeed = (random(4) == 0) ? FACE_LOOK_SLOW : FACE_LOOK_FAST;

    switch (expr)
    {
    case EXPR_SURPRISED:
    case EXPR_SHOCKED:
    case EXPR_HORROR:
      faceLookTX = 0;
      faceLookTY = -0.3f;
      faceLookSpeed = 0.6f;
      wait = 5000;
      break;
    case EXPR_HAPPY:
    case EXPR_CONTENT:
    case EXPR_LOVE:
    case EXPR_LAUGH:
    case EXPR_EXCITED:
    case EXPR_ANGRY:
    case EXPR_DELIGHT:
    case EXPR_CHEER:
    case EXPR_SILLY:
      faceLookTX = random(-15, 16) / 100.0f;
      faceLookTY = 0;
      wait = 5000;
      break;
    case EXPR_ASLEEP:
      faceLookTX = 0;
      faceLookTY = 0.3f;
      faceLookSpeed = FACE_LOOK_SLOW * 0.5f;
      wait = 5000;
      break;
    case EXPR_SLEEPY:
    case EXPR_SAD:
    case EXPR_CRY:
      faceLookTX = random(-40, 41) / 100.0f;
      faceLookTY = 0.8f;
      faceLookSpeed = FACE_LOOK_SLOW * 0.6f;
      wait = 5000;
      break;
    case EXPR_WHISTLE:
      faceLookTX = (random(2) ? 0.6f : -0.6f);
      faceLookTY = -0.8f;
      faceLookSpeed = FACE_LOOK_SLOW;
      wait = random(900, 1500);
      break;
    case EXPR_SKEPTICAL:
    case EXPR_MEH:
      faceLookTX = (random(2) ? 0.8f : -0.8f);
      faceLookTY = random(-20, 21) / 100.0f;
      faceLookSpeed = FACE_LOOK_SLOW;
      wait = random(1200, 2000);
      break;
    case EXPR_NERVOUS:
    case EXPR_SCARED:
      // darting side to side
      faceLookTX = (faceLookTX > 0) ? -random(60, 101) / 100.0f : random(60, 101) / 100.0f;
      faceLookTY = random(-20, 21) / 100.0f;
      faceLookSpeed = 0.6f;
      wait = random(200, 450);
      break;
    default:
      if (random(10) < 3)
      {
        faceLookTX = 0;
        faceLookTY = 0;
      }
      else
      {
        faceLookTX = random(-100, 101) / 100.0f;
        faceLookTY = random(-80, 81) / 100.0f;
      }
      break;
    }
    faceNextLookAt = now + wait;
  }

  // Dizzy eyes wander in a little circle
  if (expr == EXPR_DIZZY)
  {
    faceLookTX = 0.5f * cosf(now / 220.0f);
    faceLookTY = 0.4f * sinf(now / 220.0f);
    faceLookSpeed = 0.3f;
  }

  // ---- Eye shape morphs: shown shape squashes shut, swaps, opens again ----
  auto stepMorph = [](FaceShape &shown, FaceShape want, float &m) {
    if (shown != want)
    {
      m -= FACE_MORPH_STEP;
      if (m <= 0.0f)
      {
        m = 0.0f;
        shown = want;
      }
    }
    else if (m < 1.0f)
      m = fminf(1.0f, m + FACE_MORPH_STEP);
  };
  // While talking, the eyes are plain round dots (the mouth does the talking)
  bool talking = faceViseme >= 0;
  stepMorph(faceShownL, talking ? SHAPE_PILL : FACE_EXPRESSIONS[expr].shapeL, faceMorphL);
  stepMorph(faceShownR, talking ? SHAPE_PILL : FACE_EXPRESSIONS[expr].shapeR, faceMorphR);

  // ---- Blink (only for normal pill eyes) ----
  bool canBlink = faceShownL == SHAPE_PILL && faceShownR == SHAPE_PILL &&
                  expr != EXPR_WINK && expr != EXPR_SHOCKED;
  if (!faceBlinking && (int32_t)(now - faceNextBlinkAt) >= 0 && canBlink)
  {
    faceBlinking = true;
    faceBlinkStart = now;
    faceDoubleBlink = (random(5) == 0);
  }

  float blink = 0;
  if (faceBlinking)
  {
    float bp = (float)(now - faceBlinkStart) / FACE_BLINK_MS;
    if (bp >= 1.0f)
    {
      if (faceDoubleBlink)
      {
        faceDoubleBlink = false;
        faceBlinkStart = now;
      }
      else
      {
        faceBlinking = false;
        faceNextBlinkAt = now + random(1500, 4500);
      }
    }
    else
      blink = sinf(bp * PI) * 0.92f;
  }

  // ---- Ease toward targets ----
  FaceParams target = FACE_EXPRESSIONS[expr].p;
  float ease = FACE_EASE;
  if (faceViseme >= 0)
  {
    const FaceMouthShape &v = FACE_VISEMES[faceViseme];
    target.mouthW = v.mW; target.mouthThick = v.thick; target.mouthCurve = v.curve;
    target.mouthOpen = v.open; target.mouthOpenUp = v.up; target.teethBot = v.teethBot;
    target.tongue = v.tongue; target.teethOff = v.teethOff;
    target.mouthTilt = 0; target.mouthShift = 0; target.mouthWave = 0; target.grit = 0;
    // round dot eyes, no lids or extras
    target.eyeW = 16; target.eyeH = 20; target.scaleL = target.scaleR = 1.0f;
    target.lidTop = 0; target.lidSlant = 0; target.brows = 0; target.shiver = 0;
    ease = 0.55f; // mouth keeps up with speech
  }
  else if (expr == EXPR_ASLEEP) // slow breathing: the little mouth opens and closes
    target.mouthOpen = 0.12f + 0.2f * (0.5f + 0.5f * sinf(now / 1400.0f));
  else if (faceMouthMod >= 0.0f) // a sound is playing (giggle, laugh): the mouth opens with it
  {
    target.mouthOpen *= 0.15f + 0.85f * faceMouthMod;
    ease = 0.55f;
  }
  faceBlend(faceCur, target, ease);
  faceLookX = faceLerp(faceLookX, faceLookTX, faceLookSpeed);
  faceLookY = faceLerp(faceLookY, faceLookTY, faceLookSpeed);

  // Gentle breathing bob, plus a few expression-specific wiggles
  float bob = sinf(now / 800.0f) * 0.8f;
  float jx = 0, jy = 0;
  switch (expr)
  {
  case EXPR_ASLEEP:
    bob = sinf(now / 1400.0f) * 1.6f; // slow, deep breaths
    break;
  case EXPR_HAPPY:
    bob -= fabsf(sinf(now / 130.0f)) * 1.5f;
    break;
  case EXPR_LAUGH:
    bob -= fabsf(sinf(now / 80.0f)) * 2.5f;
    break;
  case EXPR_EXCITED:
  case EXPR_CHEER:
    bob -= fabsf(sinf(now / 100.0f)) * 2.0f;
    break;
  case EXPR_SHOCKED:
  case EXPR_ANGRY:
  case EXPR_SCARED:
  case EXPR_HORROR:
    jx = random(-60, 61) / 100.0f; // tremble
    jy = random(-60, 61) / 100.0f;
    break;
  default:
    break;
  }

  if (faceViseme >= 0) jx = jy = 0; // talking: steady round eyes, no trembling
  faceEX = faceLookX * FACE_LOOK_X + jx;
  faceEY = faceLookY * FACE_LOOK_Y + bob + jy;

  // Ease the squash so shape swaps look snappy
  float mL = faceMorphL * faceMorphL * (3.0f - 2.0f * faceMorphL);
  float mR = faceMorphR * faceMorphR * (3.0f - 2.0f * faceMorphR);
  faceSyL = faceClamp(faceCur.scaleL * (1.0f - blink) * mL, 0.08f, 2.0f);
  faceSyR = faceClamp(faceCur.scaleR * (1.0f - blink) * mR, 0.08f, 2.0f);
}

// Horizontal 2x bilinear expand of coverage row columns [c0, c1]; outputs are
// 4x weighted (0..1020) and indexed by screen x.
static void faceExpandRow(const uint8_t *src, uint16_t *dst, int c0, int c1)
{
  for (int i = c0; i <= c1; i++)
  {
    uint16_t a3 = src[i] * 3;
    dst[2 * i] = a3 + src[i > 0 ? i - 1 : 0];
    dst[2 * i + 1] = a3 + src[i < FACE_W - 1 ? i + 1 : FACE_W - 1];
  }
}

static inline void faceOutRow(uint16_t *out, const uint16_t *a, uint16_t wa,
                              const uint16_t *b, uint16_t wb, int x0, int x1)
{
  for (int x = x0; x <= x1; x++)
    out[x] = faceLut[(a[x] * wa + b[x] * wb) >> 4];
}

// Glow: blur the coverage with two 5-wide box passes in each direction (a tent
// filter reaching 4px), scale it, and keep the brighter of shape and glow.
// For a straight edge this reproduces the original SDF glow falloff
// ((1 - d/5)^2 * 0.3) to within a couple of percent. Integer-only.
#define FACE_GLOW_REACH 4
static uint8_t faceBlurA[FACE_W * FACE_H], faceBlurB[FACE_W * FACE_H];

// 5-tap box blur (running sum) of src into dst over the rectangle
// [xa..xb] x [ya..yb]. Values outside that rectangle are treated as zero,
// which holds because the rectangle covers everything the glow can reach.
static void faceBox5H(const uint8_t *src, uint8_t *dst, int xa, int xb, int ya, int yb)
{
  for (int y = ya; y <= yb; y++)
  {
    const uint8_t *r = src + y * FACE_W;
    uint8_t *o = dst + y * FACE_W;
    int sum = 0;
    for (int k = xa; k <= xa + 2 && k <= xb; k++)
      sum += r[k];
    for (int x = xa; x <= xb; x++)
    {
      o[x] = (sum * 205) >> 10; // /5
      if (x - 2 >= xa) sum -= r[x - 2];
      if (x + 3 <= xb) sum += r[x + 3];
    }
  }
}

static void faceBox5V(const uint8_t *src, uint8_t *dst, int xa, int xb, int ya, int yb)
{
  for (int x = xa; x <= xb; x++)
  {
    const uint8_t *c = src + x;
    uint8_t *o = dst + x;
    int sum = 0;
    for (int k = ya; k <= ya + 2 && k <= yb; k++)
      sum += c[k * FACE_W];
    for (int y = ya; y <= yb; y++)
    {
      o[y * FACE_W] = (sum * 205) >> 10;
      if (y - 2 >= ya) sum -= c[(y - 2) * FACE_W];
      if (y + 3 <= yb) sum += c[(y + 3) * FACE_W];
    }
  }
}

static void faceGlowPass()
{
  if (faceMaxX < 0)
    return;
  int xa = max(faceMinX - FACE_GLOW_REACH, 0), xb = min(faceMaxX + FACE_GLOW_REACH, FACE_W - 1);
  int ya = max(faceMinY - FACE_GLOW_REACH, 0), yb = min(faceMaxY + FACE_GLOW_REACH, FACE_H - 1);
  faceBox5H(faceAlpha, faceBlurA, xa, xb, ya, yb);
  faceBox5V(faceBlurA, faceBlurB, xa, xb, ya, yb);
  faceBox5H(faceBlurB, faceBlurA, xa, xb, ya, yb);
  faceBox5V(faceBlurA, faceBlurB, xa, xb, ya, yb);
  const int gain = (int)(FACE_GLOW_STRENGTH * 2.0f * 256.0f); // tent edge value 0.5 -> strength
  for (int y = ya; y <= yb; y++)
  {
    uint8_t *a = faceAlpha + y * FACE_W;
    const uint8_t *b = faceBlurB + y * FACE_W;
    for (int x = xa; x <= xb; x++)
    {
      uint8_t gl = (b[x] * gain) >> 8;
      if (gl > a[x])
        a[x] = gl;
    }
  }
  faceMinX = xa; faceMaxX = xb; faceMinY = ya; faceMaxY = yb;
}

// Screen-space rectangles that changed in the last faceRender() (inclusive).
struct FaceRect { int x0, y0, x1, y1; };
#define FACE_PARTS 3 // left eye (+tear), right eye (+tear), mouth

// Fast blend for the few pixels that touch the mouth inside/teeth. a: 0..255 weight of fg.
static inline uint16_t faceBlend565(uint16_t fg, uint16_t bg, uint8_t a)
{
  uint32_t w = a + (a >> 7); // 0..256
  uint32_t r = (((fg >> 11) & 31) * w + ((bg >> 11) & 31) * (256 - w)) >> 8;
  uint32_t g = (((fg >> 5) & 63) * w + ((bg >> 5) & 63) * (256 - w)) >> 8;
  uint32_t b = ((fg & 31) * w + (bg & 31) * (256 - w)) >> 8;
  return (r << 11) | (g << 5) | b;
}

// 2x bilinear upscale of buffer rect [bx0..bx1] x [by0..by1] into the framebuffer
// (sample centres at +-0.25 px). Output row 2j blends rows j-1 and j (1:3);
// row 2j+1 blends rows j and j+1 (3:1). With mouth detail, the fill and teeth
// layers are upscaled the same way and composited: bg -> fill -> teeth -> ink.
static void faceUpscaleRect(uint16_t *fb, int bx0, int by0, int bx1, int by1)
{
  static uint16_t rows[4][2][FACE_SCREEN_W];
  const uint8_t *layer[4] = {faceAlpha, faceFill, faceTeeth, faceTongue};
  int nl = faceHasDetail ? 4 : 1;
  int pi = 0; // index of "prev" row in rows[k]
  int x0 = 2 * bx0, x1 = 2 * bx1 + 1;
  const FaceTheme &th = faceTheme();

  auto expand = [&](int srcRow, int slot) {
    for (int k = 0; k < nl; k++)
      faceExpandRow(layer[k] + srcRow * FACE_W, rows[k][slot], bx0, bx1);
  };
  auto emit = [&](int outY, int wa, int wb) { // prev * wa + cur * wb
    uint16_t *out = fb + outY * FACE_SCREEN_W;
    const uint16_t *a0 = rows[0][pi], *a1 = rows[0][pi ^ 1];
    if (nl == 1)
    {
      for (int x = x0; x <= x1; x++)
        out[x] = faceLut[(a0[x] * wa + a1[x] * wb) >> 4];
      return;
    }
    const uint16_t *f0 = rows[1][pi], *f1 = rows[1][pi ^ 1];
    const uint16_t *t0 = rows[2][pi], *t1 = rows[2][pi ^ 1];
    const uint16_t *g0 = rows[3][pi], *g1 = rows[3][pi ^ 1];
    for (int x = x0; x <= x1; x++)
    {
      uint8_t a = (a0[x] * wa + a1[x] * wb) >> 4;
      uint8_t f = (f0[x] * wa + f1[x] * wb) >> 4;
      uint8_t t = (t0[x] * wa + t1[x] * wb) >> 4;
      uint8_t tg = (g0[x] * wa + g1[x] * wb) >> 4;
      if (!(f | t | tg))
      {
        out[x] = faceLut[a];
        continue;
      }
      uint16_t c = faceBlend565(th.fill, th.bg, f);
      if (tg) c = faceBlend565(th.tongue, c, tg);
      if (t) c = faceBlend565(th.teeth, c, t);
      if (a) c = faceBlend565(th.ink, c, a);
      out[x] = c;
    }
  };

  expand(max(by0 - 1, 0), pi);
  for (int j = by0; j <= by1; j++)
  {
    expand(j, pi ^ 1);
    if (j > by0)
      emit(2 * j - 1, 3, 1);
    emit(2 * j, 1, 3);
    pi ^= 1;
  }
  expand(min(by1 + 1, FACE_H - 1), pi ^ 1);
  emit(2 * by1 + 1, 3, 1);
}

// Draw the current face into a 320x172 RGB565 framebuffer (native endian, as
// used by Arduino_Canvas). Each part (eyes, mouth) is tracked separately and
// only the area it covers this frame or covered last frame is rewritten.
// Fills `out` with those screen rectangles and returns how many there are, so
// the caller can push just those to the display.
int faceRender(uint16_t *fb, FaceRect out[FACE_PARTS])
{
  // Ink boxes (buffer px, glow included) per part from the previous frame; first frame = whole screen
  static int prevBox[FACE_PARTS][4] = {{0, 0, FACE_W - 1, FACE_H - 1}, {FACE_W, FACE_H, -1, -1}, {FACE_W, FACE_H, -1, -1}};
  int box[FACE_PARTS][4];

  faceHeartPulse = 1.0f + 0.12f * fabsf(sinf(faceNow / 160.0f));
  faceStarPulse = 1.0f + 0.10f * sinf(faceNow / 120.0f);
  faceSpin = faceNow / 110.0f;

  memset(faceAlpha, 0, sizeof(faceAlpha));
  if (faceHasDetail)
  {
    memset(faceFill, 0, sizeof(faceFill));
    memset(faceTeeth, 0, sizeof(faceTeeth));
    memset(faceTongue, 0, sizeof(faceTongue));
    faceHasDetail = false;
  }
  if (faceFullRedraw)
  {
    for (int k = 0; k < FACE_PARTS; k++)
    {
      prevBox[k][0] = 0; prevBox[k][1] = 0; prevBox[k][2] = FACE_W - 1; prevBox[k][3] = FACE_H - 1;
    }
    faceFullRedraw = false;
  }
  const int reach = faceTheme().glow ? FACE_GLOW_REACH : 0;
  int allX0 = FACE_W, allY0 = FACE_H, allX1 = -1, allY1 = -1;
  auto beginPart = []() { faceMinX = FACE_W; faceMinY = FACE_H; faceMaxX = -1; faceMaxY = -1; };
  auto endPart = [&](int k) {
    box[k][0] = faceMinX; box[k][1] = faceMinY; box[k][2] = faceMaxX; box[k][3] = faceMaxY;
    if (faceMaxX >= 0)
    {
      allX0 = min(allX0, faceMinX); allY0 = min(allY0, faceMinY);
      allX1 = max(allX1, faceMaxX); allY1 = max(allY1, faceMaxY);
    }
  };

  uint32_t st0 = micros();
  float lx = FACE_EYE_LX + faceEX, rx = FACE_EYE_RX + faceEX, eyy = FACE_EYE_Y + faceEY;
  bool cry = faceCurrent == EXPR_CRY && faceViseme < 0; // no tears while talking
  // "D:" takes over the whole screen (not while talking); it pops in from 70% size
  static uint32_t horrorSince = 0;
  bool horror = faceCurrent == EXPR_HORROR && faceViseme < 0;
  if (!horror) horrorSince = 0;
  else if (!horrorSince) horrorSince = faceNow | 1;
  float hs = horror ? 0.7f + 0.3f * faceClamp((faceNow - horrorSince) / 140.0f, 0.0f, 1.0f) : 1.0f;
  if (horror && hs < 1.0f) hs += 0.06f * sinf((faceNow - horrorSince) / 140.0f * PI); // a little overshoot
  float hox = faceEX * 0.35f, hoy = faceEY * 0.35f;
  beginPart();
  if (horror) faceDrawHorror(0, hox, hoy, hs);
  else faceDrawEye(lx, eyy, faceCur, faceShownL, faceSyL, true);
  if (cry) faceDrawTear(lx - 4, eyy, 0);
  endPart(0);
  beginPart();
  if (horror) faceDrawHorror(1, hox, hoy, hs);
  else faceDrawEye(rx, eyy, faceCur, faceShownR, faceSyR, false);
  if (cry) faceDrawTear(rx + 4, eyy, 550);
  if (faceCurrent == EXPR_ASLEEP && faceViseme < 0) faceDrawZzz(rx, eyy);
  endPart(1);
  uint32_t st1 = micros();
  beginPart();
  // The mouth follows the gaze a little less than the eyes, for depth
  if (!horror) faceDrawMouth(FACE_MOUTH_X + faceEX * 0.45f, FACE_MOUTH_Y + faceEY * 0.4f, faceCur);
  endPart(2);
  uint32_t st2 = micros();
  // One glow pass over everything (parts may sit within glow reach of each other)
  faceMinX = allX0; faceMinY = allY0; faceMaxX = allX1; faceMaxY = allY1;
  if (faceTheme().glow)
    faceGlowPass();
  uint32_t st3 = micros();
  faceEyesUs = st1 - st0; faceMouthUs = st2 - st1; faceGlowUs = st3 - st2;

  uint32_t upT = micros();
  int n = 0;
  for (int k = 0; k < FACE_PARTS; k++)
  {
    // glow extends each part's ink box
    if (box[k][2] >= 0)
    {
      box[k][0] -= reach; box[k][1] -= reach;
      box[k][2] += reach; box[k][3] += reach;
    }
    // dirty = this frame's box + last frame's box, +1 for the bilinear spread
    int bx0 = max(min(box[k][0], prevBox[k][0]) - 1, 0), by0 = max(min(box[k][1], prevBox[k][1]) - 1, 0);
    int bx1 = min(max(box[k][2], prevBox[k][2]) + 1, FACE_W - 1), by1 = min(max(box[k][3], prevBox[k][3]) + 1, FACE_H - 1);
    memcpy(prevBox[k], box[k], sizeof(box[k]));
    if (bx1 < bx0 || by1 < by0)
      continue;
    if (fb)
      faceUpscaleRect(fb, bx0, by0, bx1, by1);
    out[n++] = {2 * bx0, 2 * by0, 2 * bx1 + 1, 2 * by1 + 1};
  }
  faceUpscaleUs = micros() - upT;
  return n;
}
