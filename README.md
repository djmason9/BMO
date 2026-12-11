# BMO

<p align="center">
  <img src="images/faces/smile.png" alt="Smile face" width="150">
  <img src="images/faces/love.png" alt="Love face" width="150">
  <img src="images/faces/laugh.png" alt="Laugh face" width="150">
  <img src="images/faces/excited.png" alt="Excited face" width="150">
  <img src="images/faces/silly.png" alt="Silly face" width="150">
</p>

A little animated BMO-style face for the **Waveshare ESP32-C6-LCD-1.47** (ST7789, 320x172 landscape).
The face blinks, looks around and switches between expressions on its own. Every 30 seconds it plays a
Quick Draw cowboy duel. A mood LED changes colour to match the face.

## Files

| File | What it is |
|---|---|
| `BMO.ino` | Main sketch: display, button, LEDs, serial commands |
| `face.h` | Face renderer (signed distance field shapes, about 40 fps) and the expression table |
| `duel.h` | Quick Draw duel mini-game |
| `talk.h` | Talking: turns text into lip-sync mouth shapes (captions optional, off by default) |
| `web.h` | WiFi setup and the phone control page |
| `secrets.h` | Your WiFi and Fish Audio API key. Not in git; copy `secrets.example.h` to make it |
| `images/faces/` | Face pictures used in this README |
| `platformio.ini` | PlatformIO build settings (pioarduino, Arduino core 3.x, GFX Library for Arduino 1.6.9) |

## Build and flash

```sh
~/.platformio/penv/bin/pio run -t upload --upload-port /dev/cu.usbmodem1401
```

## Phone control page (WiFi)

**Easiest: build your WiFi in.** Put your WiFi name and password in `secrets.h`. That file is kept out of git.
Then flash. The board joins your home network on boot and serves the page at **http://bmo.local** to any
device on the same network. No hotspot step is needed.

```c
#define WIFI_SSID "MyHomeWiFi"
#define WIFI_PASS "my-password"
#define FISH_API_KEY "sk-fish-..."   // for the BMO voice (see Sound below)
```

**Or set it up without reflashing (no WiFi in `secrets.h`):**

1. The board makes its own WiFi network called **BMO**, and the screen says so at boot.
2. Join **BMO** on the iPhone. The setup page should pop up. If it doesn't, open **http://192.168.4.1**.
3. Tap **WiFi settings**, enter your home WiFi name and password, then tap **Save and restart**.
   The board only supports 2.4 GHz networks.

**After that:**

- The board joins your home WiFi. Its address and IP show on screen for a few seconds at boot.
- Open **http://bmo.local** on the iPhone. Use Share → **Add to Home Screen** to get it as an app icon.
- If the home WiFi can't be reached at boot, it falls back to the **BMO** hotspot.
- To go back to hotspot mode, use **WiFi settings → Forget WiFi**.

**On the page:**

- **Live preview:** a mint handheld at the top shows the face the board is showing now. Poke, Duel and Theme
  are its round buttons.
- **Faces:** each face is a little screen drawing; tap one to show it.
- **Refresh:** pull down from the top to reload the page. Home-screen web apps don't have this built in, so
  the page adds it.
- **Home-screen icon:** served from `/apple-touch-icon.png`.

**BMO voice on the phone: https://fish.audio/app/billing/**

- Tap **Voice key** once and paste your Fish Audio key (`sk-fish-...`). It's saved in that phone's browser
  only, never on the board, so others on your WiFi can't read it.
- With **Sound on phone** switched on, *Say* asks Fish Audio for the BMO voice and plays it through the phone
  speaker. The board's mouth timing is stretched to the clip's length, so the lip-sync lines up. A sentence
  takes about 1.5–2 s to arrive.
- It only ever uses the **free** model (`s3-pro-free`). If the key is wrong or the free limit is reached, the
  face talks silently and the page says why.

**Talking from the page:**


- **Say something:** type text (up to 240 characters) or tap a quick phrase. The face lip-syncs the words.
  There are no captions on the screen; set `TALK_CAPTIONS 1` in `talk.h` to turn them back on. **Stop** cuts it off.
- **Faces:** tap any of the 25 expressions to show it. The current face is highlighted.
- **Fun:** Poke, start a Duel, or switch Theme (mint / glow).

While talking, the eyes switch to plain round dots, with no tears, shaking or other extras from the current face, and the mouth lip-syncs. When it finishes, the eyes go
back to the face that was showing.

**No automatic duels while you use the page.** The automatic duel is paused while the page is open, and for
20 seconds after you close it or lock the phone. A duel that was just about to start is called off as soon
as you use the page. It is also held off until a sentence finishes. The page's
**Duel** button still starts one whenever you like.

### Mouth shapes (lip-sync)

Each letter maps to a mouth shape, based on a standard lip-sync chart. *th*, *ch* and *sh* count as
one sound.

| Letters | Shape |
|---|---|
| A, I (and digits) | Wide open, teeth top and bottom |
| E | Wide, teeth showing |
| O | Small round "oh" |
| U | Rounder "oo" |
| Q, W | Pursed |
| L | Open, tongue up |
| N | Teeth together, wide |
| TH | Half open, tongue |
| B, M, P | Lips closed |
| F, V | Nearly closed |
| CH, SH, J | Teeth together |
| Other consonants | Mid open, teeth |
| Space / punctuation | Rest (closed smile) |

Timing is set in `talk.h`:

| Setting | Value |
|---|---|
| Each letter | 70 ms |
| Comma | 240 ms pause |
| End of sentence | 420 ms pause |

The shapes are in `FACE_VISEMES` in `face.h`. This letter timing is what the mouth uses now, with no sound.
Once the speaker is in, the mouth will follow the loudness of the BMO voice instead (see Sound below).

## Controls

**BOOT button (GPIO 9)**

| Press | Action |
|---|---|
| Short press | Poke the face: random reaction |
| Double press | Start a duel and play it yourself |
| Long press | Cycle backlight brightness. During a duel: quit the duel |
| During a duel | Press at **DRAW!** to shoot. Pressing before DRAW! is a foul |

**Serial (115200 baud)**

| Key | Action |
|---|---|
| `g` | Start a duel (CPU vs CPU) |
| `G` | Start a duel as the player |
| `n` | Poke the face |
| `T` | Say a test sentence |
| `W` | Print the WiFi address |
| `t` | Switch colour theme (mint / glow) |
| `0`–`9`, `A`–`P` (no `G`) | Show an expression by index (see below) |
| `s` | Dump the frame as raw RGB565 after a `FRAME` marker |

## Expressions

The code under each face is the serial key that shows it.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| <img src="images/faces/neutral.png" alt="Neutral face" width="150"><br>`0` Neutral | <img src="images/faces/smile.png" alt="Smile face" width="150"><br>`1` Smile | <img src="images/faces/happy.png" alt="Happy face" width="150"><br>`2` Happy | <img src="images/faces/content.png" alt="Content face" width="150"><br>`3` Content | <img src="images/faces/surprised.png" alt="Surprised face" width="150"><br>`4` Surprised |
| <img src="images/faces/smirk.png" alt="Smirk face" width="150"><br>`5` Smirk | <img src="images/faces/sad.png" alt="Sad face" width="150"><br>`6` Sad | <img src="images/faces/sleepy.png" alt="Sleepy face" width="150"><br>`7` Sleepy | <img src="images/faces/wink.png" alt="Wink face" width="150"><br>`8` Wink | <img src="images/faces/love.png" alt="Love face" width="150"><br>`9` Love (heart eyes) |
| <img src="images/faces/laugh.png" alt="Laugh face" width="150"><br>`A` Laugh | <img src="images/faces/dizzy.png" alt="Dizzy face" width="150"><br>`B` Dizzy | <img src="images/faces/meh.png" alt="Meh face" width="150"><br>`C` Meh | <img src="images/faces/angry.png" alt="Angry face" width="150"><br>`D` Angry (gritted teeth) | <img src="images/faces/shocked.png" alt="Shocked face" width="150"><br>`E` Shocked |
| <img src="images/faces/whistle.png" alt="Whistle face" width="150"><br>`F` Whistle | <img src="images/faces/skeptical.png" alt="Skeptical face" width="150"><br>`H` Skeptical | <img src="images/faces/cry.png" alt="Cry face" width="150"><br>`I` Cry | <img src="images/faces/nervous.png" alt="Nervous face" width="150"><br>`J` Nervous | <img src="images/faces/excited.png" alt="Excited face" width="150"><br>`K` Excited (star eyes) |
| <img src="images/faces/silly.png" alt="Silly face" width="150"><br>`L` Silly (one eye shut, tongue) | <img src="images/faces/delight.png" alt="Delight face" width="150"><br>`M` Delight (dome mouth) | <img src="images/faces/grin.png" alt="Grin face" width="150"><br>`N` Grin (with tongue) | <img src="images/faces/cheer.png" alt="Cheer face" width="150"><br>`O` Cheer (top and bottom teeth) | <img src="images/faces/scared.png" alt="Scared face" width="150"><br>`P` Scared (tremble marks) |

The face background colour is the first value in the MINT row of `FACE_THEMES` in `face.h`.
It is currently RGB 215, 255, 220.

## Mood LED

There are two LEDs, and both show the mood colour:

- the on-board WS2812 on **GPIO 8**
- an external WS2812B/SK6812 mini LED on **GPIO 18**, at 3x the on-board brightness (`MOOD_GAIN`)

### Wiring the external LED

| LED pad | Board pin |
|---|---|
| **DIN** (data in, *not* DOUT) | **GPIO 18** |
| 5V / VCC | 5V (VBUS) |
| GND | GND |

- Put a **300–470 Ω resistor** in the data wire, close to the LED. It protects the data line.
- The board's data signal is 3.3 V, and a 5 V WS2812B sometimes doesn't read it reliably. If the LED stays
  dark or flickers, add a **1N4148 diode in the 5V wire**. That drops the LED's supply to about 4.3 V so it
  reads 3.3 V data reliably.
- If the colours look swapped (for example red shows as green), change `LED_COLOR_ORDER_GRB` for
  `PIN_MOOD` in `ledWrite()`.
- Leave GPIO 9 alone. It is the BOOT button and controls boot mode.

### Mood colours

| Mood | Colour |
|---|---|
| Neutral, and any face without its own colour | Old Apple laptop sleep pulse: warm white, about 12 breaths a minute, short rest off between breaths |
| Smile | Yellow |
| Content | Soft green |
| Happy, Laugh, Cheer, Delight | Orange |
| Grin, Silly | Lime / yellow-green |
| Smirk | Purple |
| Wink, Love | Pink / rose |
| Whistle | Cyan |
| Skeptical | Amber |
| Meh | Grey |
| Sleepy | Dim violet, breathing |
| Sad, Cry | Blue |
| Excited | Gold |
| Surprised, Shocked | White |
| Nervous, Scared | Flickering pale violet |
| **Angry** | **Bright red, throbbing** |
| Dizzy | Rainbow cycle |
| Duel | Amber while waiting, flashing white on DRAW!, red on a hit |

LED updates are limited to about 20 per second. Each LED write is slow, and updating every frame
dropped the face from 40 fps to about 30.

## Wiring diagram

All parts share the board's **GND**. The mood LED is fitted. The speaker amp is **planned**: GPIO 19, 20
and 23 are suggestions, so check they are on your header before wiring. If you use other pins, update the
code and this README.

### Mood LED (fitted)

```
  Waveshare ESP32-C6                         WS2812B / SK6812 mini LED
 +------------------+                       +-------------------------+
 |                  |      330 ohm          |                         |
 |          GPIO 18 o-----/\/\/\------------o DIN                     |
 |                  |                       |                         |
 |       5V (VBUS)  o-----------------------o 5V   (optional 1N4148   |
 |                  |                       |       diode in this wire)|
 |              GND o-----------------------o GND                     |
 |                  |                       |                         |
 +------------------+                       |  DOUT  (not connected)  |
                                            +-------------------------+
```

### Speaker amp (planned)

```
  Waveshare ESP32-C6                         MAX98357A I2S amp
 +------------------+                       +-------------------------+
 |          GPIO 19 o-----------------------o BCLK                    |
 |          GPIO 20 o-----------------------o LRC                     |
 |          GPIO 23 o-----------------------o DIN                     |
 |                  |                       |                         |
 |              3V3 o-----------+-----------o VIN                     |
 |                  |           +-----------o GAIN  (low gain)        |
 |              GND o-----------------------o GND                     |
 |                  |                       |                         |
 +------------------+                       o SD   (leave open)       |
                                            |                         |
                                            |  OUT+ o----+            |
                                            |  OUT- o--+ |            |
                                            +----------|-|------------+
                                                       | |
                                                  +----+-+----+
                                                  |  -     +  |
                                                  |  R0812    |
                                                  |  speaker  |
                                                  +-----------+
```

### Connection list

| From | To | Notes |
|---|---|---|
| Board **GPIO 18** | 330 Ω resistor → LED **DIN** | Put the resistor close to the LED |
| Board **5V (VBUS)** | LED **5V** | Add a 1N4148 diode (stripe toward the LED) only if the LED flickers or stays dark |
| Board **GND** | LED **GND** | |
| Board **GPIO 19** *(planned)* | Amp **BCLK** | Bit clock |
| Board **GPIO 20** *(planned)* | Amp **LRC** | Word select (left/right clock) |
| Board **GPIO 23** *(planned)* | Amp **DIN** | Audio data |
| Board **3V3** | Amp **VIN** and amp **GAIN** | 3.3 V and low gain keep it gentle on the small speaker |
| Board **GND** | Amp **GND** | |
| Amp **OUT+ / OUT−** | Speaker tabs | Polarity doesn't matter for one speaker |

Tips:

- Keep all grounds joined: board, LED and amp.
- The amp's outputs are bridged, so **OUT− is not ground**. Wire the speaker only between OUT+ and OUT−,
  and never connect either output to GND.
- Tin the speaker's gold spring tabs quickly. They sit in a plastic frame that melts easily.
- Avoid GPIO 9 (BOOT button and boot mode) and the display, SD and USB pins listed below.

## Pins in use

| GPIO | Use |
|---|---|
| 6, 7 | Display MOSI, SCLK |
| 14, 15, 21, 22 | Display CS, DC, RST, backlight |
| 4, 5 | SD card (CS, MISO) |
| 8 | On-board WS2812 |
| 9 | BOOT button |
| 12, 13 | USB |
| 18 | External mood LED |
| 19, 20, 23 | Speaker amp (planned) |

WiFi uses about 50 KB of RAM. That is why `flushRect()` sends rectangles through a small 16 KB buffer
in strips instead of a full-screen copy.

## Sound (BMO voice) - planned

**Status:** the parts are ordered or planned, and the audio code isn't written yet. For now, text from the phone
page makes the mouth lip-sync silently.

### Parts

| Part | Notes |
|---|---|
| **MAX98357A I2S amp** (recommended) | Adafruit #3006, SparkFun DEV-14809 or a clone, about $3–8. It takes digital audio from the board, so no filter parts are needed |
| **R0812R21AS speaker** | Small phone loudspeaker. Probably 8 Ω and under 1 W; a multimeter should read about 6–8 Ω across the tabs |

**An amp is required.** A GPIO pin gives only a few mA at 3.3 V, so wiring the speaker straight to a pin
would be nearly silent and could damage the pin.

Alternative: a **SparkFun TPA2005D1** (analog amp) also works. Drive it with PWM from one GPIO through a
1 kΩ / 10 nF filter and a 10 µF capacitor, connecting VCC to 3V3. It sounds lower quality (hissy), so the
MAX98357A is better for a voice.

MAX98357A GAIN pin settings:

| GAIN pin | Gain |
|---|---|
| 100 kΩ to GND | 15 dB |
| GND | 12 dB |
| Open | 9 dB |
| **3V3** | **6 dB (use this one)** |
| 100 kΩ to 3V3 | 3 dB |

Power the amp from 3V3, not 5V, so it can't overdrive the tiny speaker.

### How it will work

1. You type text on the phone page (http://bmo.local).
2. The board sends it securely to the **Fish Audio API** (`POST https://api.fish.audio/v1/tts`) with:
   - `reference_id` `323847d4c5394c678e5909c2206725f6` (the BMO voice model)
   - header `model: s3-pro`. The older `s1` model retires on 31 December 2026. Requests that still name s1 after
     that get S3 Pro at the same price, but name `s3-pro` anyway.
   - format `wav` or `pcm` at 16 kHz
3. The audio comes back as 16-bit mono and streams to the amp as it arrives. A test sentence took about
   0.75 s to come back.
4. The mouth follows the loudness of the actual audio, so lip-sync matches the voice.
5. If WiFi or the API fails, it falls back to the silent letter-timed lip-sync.

Later, common lines ("Hi friend!", giggles, "Draw!", "I win!") can be made into clips ahead of time and stored
in flash. They would play instantly with no internet, for automatic reactions like pokes and duels.

### Fish Audio setup

- Create an API key on fish.audio under API keys (developer settings). It starts with `sk-fish-`.
- Put it in `secrets.h` as `#define FISH_API_KEY "..."`. That file is in `.gitignore`.
- Only use the official API key. **Don't** use the bearer token from the fish.audio website's network requests;
  that's your login session.
- Each sentence uses Fish Audio credits.
- The BMO voice is a community clone of a real voice actor. Keep it to this personal gadget and check the
  model's terms before sharing recordings.

Test the voice from a Mac (it plays through the Mac speakers):

```sh
FISH_API_KEY=$(sed -nE 's/^#define FISH_API_KEY "(.*)"/\1/p' secrets.h)
curl -sS https://api.fish.audio/v1/tts \
  -H "Authorization: Bearer $FISH_API_KEY" -H "Content-Type: application/json" -H "model: s3-pro" \
  -d '{"text":"Hi friend! Who wants to play video games?","reference_id":"323847d4c5394c678e5909c2206725f6","format":"wav","sample_rate":16000}' \
  -o bmo.wav && afplay bmo.wav
```

### Memory

The secure connection needs about 40–50 KB of RAM, and about 88 KB is free with WiFi running. Audio is
streamed to the amp in small chunks rather than stored whole.
