// audio.h - sound out through a MAX98357A I2S amp (BMO's voice, test beeps).
//
// The phone gets the BMO voice from Fish Audio, turns it into 16 kHz 8-bit mu-law
// and sends it here in small chunks (POST /api/audio, see web.h). The chunks go
// into a 2 s ring buffer, and a background task decodes them and feeds the amp,
// so the face keeps animating while it talks. The task also measures how loud
// the sound is, so the mouth can follow it.
//
// Wiring: GPIO 19 -> BCLK, GPIO 20 -> LRC, GPIO 23 -> DIN, 3V3 -> Vin + GAIN, GND -> GND.
#pragma once
#include <ESP_I2S.h>
#include <Preferences.h>

#define PIN_I2S_BCLK 19
#define PIN_I2S_LRC  20
#define PIN_I2S_DIN  23
#define AUDIO_RATE   16000
#define AUDIO_RING   32768  // bytes of mu-law (1 byte per sample) = about 2 s
#define AUDIO_PREBUF 4800   // start playing once 0.3 s has arrived
#define AUDIO_VOLUME_DEFAULT 60 // 0..100 loudness until set from the page (saved; the phone already normalises the voice)
#define AUDIO_STALL_MS 3000 // no data for this long while streaming: treat the line as finished

static I2SClass audioI2s;
static uint8_t audioRing[AUDIO_RING];
// Free-running counters: head = bytes written by the web code, tail = bytes played by the task
static volatile uint32_t audioHead = 0, audioTail = 0;
static volatile bool audioEnded = true, audioPlayingNow = false;
static volatile uint8_t audioLvl = 0;          // loudness of what is coming out of the speaker now, 0..255
static volatile uint32_t audioIdNow = 0;       // which line is streaming (0 = none)
static volatile uint32_t audioLastPush = 0;
static volatile uint32_t audioStartTail = 0; // tail when the current clip started
static portMUX_TYPE audioMux = portMUX_INITIALIZER_UNLOCKED;
static bool audioOk = false;
static volatile int audioVolQ = AUDIO_VOLUME_DEFAULT * 256 / 100; // volume as 0..256
static uint8_t audioVolPct = AUDIO_VOLUME_DEFAULT;

uint8_t audioVolume() { return audioVolPct; }
// Set the volume (0..100) and remember it across restarts (save = false: just set it, e.g. while dragging).
void audioSetVolume(int pct, bool save = true)
{
  pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
  audioVolPct = pct;
  audioVolQ = pct * 256 / 100;
  if (!save) return;
  Preferences p;
  p.begin("bmo", false);
  p.putUChar("vol", pct);
  p.end();
}

static inline int16_t audioUlawDecode(uint8_t u)
{
  u = ~u;
  int t = (((u & 0x0F) << 3) + 0x84) << ((u & 0x70) >> 4);
  return (u & 0x80) ? (0x84 - t) : (t - 0x84);
}

static inline uint8_t audioUlawEncode(int s)
{
  int sign = s < 0 ? 0x80 : 0;
  if (s < 0) s = -s;
  if (s > 32635) s = 32635;
  s += 0x84;
  int e = 7;
  for (int m = 0x4000; !(s & m) && e > 0; m >>= 1) e--;
  return ~(sign | (e << 4) | ((s >> (e + 3)) & 0x0F));
}

uint32_t audioFree() { return AUDIO_RING - (audioHead - audioTail); }
uint32_t audioId() { return audioIdNow; }
bool audioIsPlaying() { return audioPlayingNow; }
bool audioBusy() { return !audioEnded || audioHead != audioTail || audioPlayingNow; }
float audioLevel() { return audioLvl / 255.0f; }
// How much of the current clip has come out of the speaker, in ms. The task hands samples to the
// DMA up to 256 + 1440 (6 x 240) samples ahead of the speaker, so those are not counted yet.
uint32_t audioPlayedMs()
{
  int32_t n = (int32_t)(audioTail - audioStartTail) - (256 + 1440);
  return n > 0 ? n / (AUDIO_RATE / 1000) : 0;
}

// Throw away anything not yet played.
static void audioFlush()
{
  portENTER_CRITICAL(&audioMux);
  audioTail = audioHead;
  portEXIT_CRITICAL(&audioMux);
}

// A new line of speech is about to stream in, tagged with `id`.
void audioStart(uint32_t id)
{
  audioFlush();
  audioStartTail = audioTail;
  audioIdNow = id;
  audioLastPush = millis();
  audioEnded = false;
}

// Add mu-law samples. Returns how many fit (the rest should be sent again later).
size_t audioPush(const uint8_t *d, size_t n)
{
  uint32_t h = audioHead, f = audioFree();
  if (n > f) n = f;
  for (size_t i = 0; i < n; i++) audioRing[(h + i) % AUDIO_RING] = d[i];
  portENTER_CRITICAL(&audioMux);
  audioHead = h + n;
  portEXIT_CRITICAL(&audioMux);
  audioLastPush = millis();
  return n;
}

void audioEnd() { audioEnded = true; }               // everything has been sent; play out what is left
void audioStop() { audioIdNow = 0; audioEnded = true; audioFlush(); } // cut it off now

// A short tone (for testing the speaker, and the boot chirp). Replaces anything playing.
void audioBeep(int hz, int ms, float vol = 0.35f)
{
  if (!audioOk) return;
  audioStart(0);
  int n = AUDIO_RATE * ms / 1000, fade = AUDIO_RATE / 200; // 5 ms fade in/out, no clicks
  uint8_t buf[256];
  for (int i = 0; i < n;)
  {
    int k = 0;
    for (; k < (int)sizeof(buf) && i < n; k++, i++)
    {
      float env = fminf(1.0f, fminf(i, n - 1 - i) / (float)fade);
      buf[k] = audioUlawEncode((int)(sinf(2.0f * PI * hz * i / AUDIO_RATE) * vol * env * 32767.0f));
    }
    audioPush(buf, k);
  }
  audioEnd();
}

// ---- Little voice synth: BMO's giggle and laugh, made on the board (no internet needed) ----
// Each syllable is a short pitch glide built from 6 harmonics, weighted toward a formant
// (about 2.3 kHz sounds like "hee", about 1 kHz like "ha"), with a puff of breath noise at the start.
struct AudioSyl { uint16_t f0, f1, ms, gapMs, formant; };
static const AudioSyl AUDIO_GIGGLE[] = { // hee-hee-hee-hee
  {760, 700, 70, 45, 2300}, {830, 760, 70, 45, 2300}, {800, 720, 70, 45, 2300}, {740, 610, 100, 140, 2300}};
static const AudioSyl AUDIO_LAUGH[] = { // ha-ha-ha-ha-haaa
  {540, 500, 120, 70, 1000}, {525, 480, 120, 70, 1000}, {505, 460, 120, 70, 1000}, {485, 430, 120, 70, 1000}, {465, 350, 230, 0, 1000}};
static int16_t audioSine[256];

// Push syllables into the buffer (call between audioStart() and audioEnd()). Returns their length in ms.
static uint32_t audioSyllables(const AudioSyl *syl, int count, float pitch, float vol)
{
  uint8_t buf[256];
  int k = 0;
  uint32_t ms = 0, noise = 12345;
  auto put = [&](int s) { buf[k++] = audioUlawEncode(s); if (k == sizeof(buf)) { audioPush(buf, k); k = 0; } };
  for (int si = 0; si < count; si++)
  {
    const AudioSyl &y = syl[si];
    float f0 = y.f0 * pitch, f1 = y.f1 * pitch;
    float w[7], wsum = 0, mid = (f0 + f1) * 0.5f;
    for (int h = 1; h <= 6; h++)
    {
      float d = (h * mid - y.formant) / 400.0f;
      w[h] = 0.3f / h + expf(-d * d);
      wsum += w[h];
    }
    // Integer inner loop (the C6 has no FPU): weights in 1/256ths, phase as a 32-bit fraction of a turn
    int wq[7], wtot = 0;
    for (int h = 1; h <= 6; h++) { wq[h] = (int)(w[h] / wsum * 256.0f); wtot += wq[h]; }
    int n = AUDIO_RATE * y.ms / 1000, att = AUDIO_RATE * 8 / 1000, rel = n * 35 / 100, breath = AUDIO_RATE * 18 / 1000;
    int32_t inc = (int32_t)(f0 * (4294967296.0f / AUDIO_RATE)), dinc = (int32_t)((f1 - f0) * (4294967296.0f / AUDIO_RATE) / n);
    int volq = (int)(vol * 256.0f);
    uint32_t ph = 0;
    for (int i = 0; i < n; i++)
    {
      ph += (uint32_t)inc;
      inc += dinc;
      int32_t v = 0;
      for (int h = 1; h <= 6; h++) v += wq[h] * audioSine[(uint8_t)((ph * h) >> 24)];
      v /= (wtot ? wtot : 1);
      int env = 256; // 0..256: 8 ms attack, release over the last 35%
      if (i < att) env = i * 256 / att;
      if (n - i < rel) env = min(env, (n - i) * 256 / rel);
      noise = noise * 1664525u + 1013904223u;
      int32_t nz = i < breath ? (int32_t)(int16_t)(noise >> 16) * (breath - i) / (4 * breath) : 0;
      put((int)(((v * env >> 8) + nz) * volq >> 8));
    }
    for (int i = 0; i < AUDIO_RATE * y.gapMs / 1000; i++) put(0);
    ms += y.ms + y.gapMs;
  }
  if (k) audioPush(buf, k);
  return ms;
}

// Giggle, then laugh. Returns how long the giggle part lasts (ms), so the face can switch to laughing.
uint32_t audioGiggleLaugh()
{
  if (!audioOk) return 0;
  audioStart(0);
  float pitch = random(92, 109) / 100.0f; // a little different every time
  uint32_t g = audioSyllables(AUDIO_GIGGLE, sizeof(AUDIO_GIGGLE) / sizeof(AUDIO_GIGGLE[0]), pitch, 0.9f);
  audioSyllables(AUDIO_LAUGH, sizeof(AUDIO_LAUGH) / sizeof(AUDIO_LAUGH[0]), pitch, 0.9f);
  audioEnd();
  return g;
}

static void audioTask(void *)
{
  static int16_t out[256];
  // Loudness history: the amp's DMA buffers hold about 90 ms, so the level shown on the
  // face is delayed by that much to match what is actually coming out of the speaker.
  static uint8_t hist[8];
  uint8_t hi = 0;
  float env = 0;
  for (;;)
  {
    uint32_t t = audioTail, avail = audioHead - t;
    if (!audioEnded && millis() - audioLastPush > AUDIO_STALL_MS) audioEnded = true; // phone went away
    if (!audioPlayingNow)
    {
      if (avail >= AUDIO_PREBUF || (audioEnded && avail > 0)) audioPlayingNow = true;
      else { audioLvl = 0; vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    }
    if (!avail) // ran dry: finished, or wait for more (the amp outputs silence meanwhile)
    {
      audioPlayingNow = false;
      memset(hist, 0, sizeof(hist));
      audioLvl = 0;
      env = 0;
      continue;
    }
    uint32_t n = avail < 256 ? avail : 256;
    int peak = 0, vq = audioVolQ;
    for (uint32_t i = 0; i < n; i++)
    {
      int s = audioUlawDecode(audioRing[(t + i) % AUDIO_RING]);
      if (abs(s) > peak) peak = abs(s); // loudness before the volume, so the mouth moves at any volume
      out[i] = (s * vq) >> 8;
    }
    portENTER_CRITICAL(&audioMux);
    bool ok = audioTail == t; // not flushed while we were reading
    if (ok) audioTail = t + n;
    portEXIT_CRITICAL(&audioMux);
    if (!ok) continue;
    float p = peak / 32767.0f;
    env = p > env ? p : env * 0.8f; // fast attack, short release
    hist[hi & 7] = (uint8_t)fminf(env * 255.0f, 255.0f);
    audioLvl = hist[(hi - 5) & 7];
    hi++;
    audioI2s.write((uint8_t *)out, n * 2); // blocks until the DMA has room: this paces playback
  }
}

void audioBegin()
{
  Preferences p;
  p.begin("bmo", true);
  audioVolPct = p.getUChar("vol", AUDIO_VOLUME_DEFAULT);
  p.end();
  audioVolQ = audioVolPct * 256 / 100;
  for (int i = 0; i < 256; i++) audioSine[i] = (int16_t)(sinf(2.0f * PI * i / 256.0f) * 32767.0f);
  audioI2s.setPins(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DIN);
  // Mono, sent on both left and right slots (the amp plays (L+R)/2 with SD left open)
  audioOk = audioI2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_BOTH);
  if (!audioOk) { Serial.println("I2S amp init failed"); return; }
  xTaskCreate(audioTask, "audio", 3072, nullptr, 3, nullptr);
}
