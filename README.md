# BMO

<p align="center">
  <img src="images/faces/smile.png" alt="Smile face" width="150">
  <img src="images/faces/love.png" alt="Love face" width="150">
  <img src="images/faces/laugh.png" alt="Laugh face" width="150">
  <img src="images/faces/excited.png" alt="Excited face" width="150">
  <img src="images/faces/silly.png" alt="Silly face" width="150">
</p>

A little animated BMO-style face for the **Waveshare ESP32-C6-LCD-1.47** (ST7789, 320x172 landscape).
The face blinks, looks around and switches between expressions on its own, resting on the neutral face most of
the time. Every 30 seconds it plays a
Quick Draw duel between two 8-bit Abe Lincolns, Rebecca and Darren. A mood LED changes colour to match the face.

## Files

| File | What it is |
|---|---|
| `BMO.ino` | Main sketch: display, button, LEDs, serial commands |
| `face.h` | Face renderer (signed distance field shapes, about 40 fps) and the expression table |
| `duel.h` | Quick Draw duel mini-game: two 8-bit Abe Lincolns on yellow, cyan and magenta bands |
| `audio.h` | Speaker: plays sound through the MAX98357A I2S amp |
| `talk.h` | Talking: turns text into lip-sync mouth shapes (captions optional, off by default) |
| `web.h` | WiFi setup and the phone control page |
| `images/faces/` | Face pictures used in this README |
| `platformio.ini` | PlatformIO build settings (pioarduino, Arduino core 3.x, GFX Library for Arduino 1.6.9) |

## Materials

### Electronics

| Qty | Part | Notes |
|---|---|---|
| 1 | **Waveshare ESP32-C6-LCD-1.47** | The brain and the **screen**: the board has a built-in 1.47" 172x320 ST7789 IPS display, WiFi, a USB-C port and a BOOT button |
| 1 | **MAX98357A I2S amp** | Adafruit #3006, SparkFun DEV-14809 or a clone, about $3–8. See [Speaker amp](#speaker-amp) |
| 1 | **Speaker**, R0812R21AS (or any small 8 Ω, ≤1 W) | Small phone loudspeaker with gold spring tabs; reads about 6–8 Ω on a multimeter |
| 1 | **WS2812B / SK6812 mini LED** (single, on a small PCB) | The external mood LED on GPIO 18 |
| 1 | **330 Ω resistor** (300–470 Ω is fine) | In the LED data wire, close to the LED |
| 1 | 1N4148 diode (optional) | In the LED 5 V wire, only if the LED flickers or stays dark |
| 1 | **USB-C socket breakout** | For the external USB-C port on the case (data + power) |
| 2 | 5.1 kΩ resistors (only if the breakout lacks them) | CC1 and CC2 to GND; most breakouts already have them (marked "512") |

### Magnets

The back lid is held on by 8 neodymium disc magnets, one in each corner of the case and one in each corner
of the lid (sizes from `bmo-case.sc`):

| Qty | Size | Where |
|---|---|---|
| 4 | **4 mm × 3 mm** disc | Case corners ("Magnet Case TL/TR/BL/BR") |
| 4 | **5 mm × 1.5 mm** disc (pockets are 5.2 × 1.6 mm) | Back lid corners ("Magnet Lid TL/TR/BL/BR") |

- Check the polarity before gluing: hold each lid magnet over its case magnet so they **attract**, then glue
  both in that way round.
- A drop of super glue (CA) or epoxy in each pocket holds them.

### Wire and supplies

| Item | Notes |
|---|---|
| **Hook-up wire, 26–30 AWG** | Silicone-insulated stranded is easiest to route inside the case. About 1 m total in a few colours (red 5V/3V3, black GND, others for signals) |
| Heat-shrink tubing | Small (1.5–2 mm) for the resistor and diode joints |
| Solder and a fine-tip iron | Be quick on the speaker's spring tabs: their plastic frame melts easily |
| Super glue or epoxy | For the magnets |

Wire lengths and runs:

| Run | Wires | Notes |
|---|---|---|
| Board → amp | 6 (BCLK, LRC, DIN, 3V3, GAIN, GND) | GAIN can jumper from Vin on the amp |
| Amp → speaker | 2 | From the screw terminal + / −; never to GND |
| Board → mood LED | 3 (GPIO 18, 5V, GND) | Resistor in the data wire |
| Board → USB-C socket | 4 (D−, D+, VBUS, GND) | Keep D− / D+ short (a few cm) and twisted together |

### Printed parts

From `bmo-case.sc` (and `bmo-heart-no-notch.stl`): case, back lid, speaker panel, lens, D-pad, buttons
(A, B, diamond), shoulders, arms and legs.

## Build and flash

```sh
~/.platformio/penv/bin/pio run -t upload --upload-port /dev/cu.usbmodem1401
```

## Phone control page (WiFi)

WiFi is set up from your phone, not built into the firmware.

**First time (or a new WiFi):**

1. Power BMO on. With no WiFi saved, it makes its own open WiFi network called **BMO**. The screen shows
   a setup card: a little BMO face with a WiFi signal, "Join WiFi **BMO**, then open **192.168.4.1**".
   When your phone joins, the card changes to "Hi phone! Pick your WiFi". Press the BOOT button to hide
   the card and see the face.
2. On the phone, go to Settings → WiFi and join **BMO**. The setup page pops up by itself. If it
   doesn't, open **http://192.168.4.1/wifi**.
3. Tap your network in the list (the strongest is at the top, with signal bars and 🔒 for ones that need a
   password), enter the password (tick **Show password** to check it), then tap **Save & restart**.
   A password is required (8+ characters): BMO won't save a WiFi without one, so open networks can't be used.
   Not listed? Tap **Scan again**, or type the name in **Not listed?**. Only 2.4 GHz networks work.
4. BMO restarts and joins your WiFi. Re-join your home WiFi on the phone and open **http://bmo.local**.

**After that:**

- The WiFi name and password are saved on the board (Preferences `bmo`: `ssid` / `pass`), so they survive
  restarts and reflashing.
- At boot the screen shows "Joining <your WiFi>" with an animated signal, then "Connected! bmo.local" and
  the IP for a few seconds. If it can't find your WiFi, the setup card says so.
- Open **http://bmo.local** on the iPhone. Use Share → **Add to Home Screen** to get it as an app icon.
- If the saved WiFi can't be reached at boot (router off, moved house), BMO turns the **BMO** hotspot back
  on so you can set a new one. If nobody joins the hotspot, it retries the saved WiFi every 5 minutes.
- To change WiFi: tap the **Settings** gear under the face on the control page (see below).

**On the page:**

- **Top:** "BMO" with its IP address next to it.
- **Settings (the yellow gear, first of the round buttons under the face):** opens a panel with:
  - **WiFi:** which network BMO is on, its IP and signal. **Find networks** lists nearby networks with
    signal bars (🔒 = needs a password); tap one, enter the password, then **Save & restart**.
    **Forget WiFi** sends BMO back to the **BMO** hotspot.
  - **BMO voice (Fish Audio key):** shows whether a key is set (last 4 characters), with **Save key**,
    **Remove** and **Get a key**. Below it, **Voice** picks one of four BMO voices (BMO 1–4, BMO 1 by
    default). Tapping one saves it on that phone and says "Hi! I am BMO 3." in it. The voice ids are in
    `VOICES` in `web_page.h`.
- **Live preview:** a mint handheld at the top shows the face the board is showing now. Settings (gear), Duel,
  Theme and Sleep are its round buttons. (Poke is on the BOOT button only.)
- **Faces:** each face is a little screen drawing; tap one to show it.
- **Refresh:** pull down from the top to reload the page. Home-screen web apps don't have this built in, so
  the page adds it.
- **Home-screen icon:** served from `/apple-touch-icon.png`.

**BMO voice (Fish Audio billing: https://fish.audio/app/billing/)**

- Tap the **gear** and paste your Fish Audio key (`sk-fish-...`) under **BMO voice**. It's saved in that
  phone's browser only, never on the board, so others on your WiFi can't read it.
- The sound button switches between three modes. Tap it to move to the next one:
  - **Sound on BMO** (the default): *Say* asks Fish Audio for the BMO voice, then the phone streams it to the
    board's speaker. The mouth waits for the sound to start and closes when the sound goes quiet.
  - **Sound on phone:** the voice plays through the phone speaker instead.
  - **Sound off:** the face talks silently.
- On BMO, the mouth follows the speaker's playback exactly. On the phone, the mouth starts when the phone's
  sound starts, and its timing is stretched to the clip's length. A sentence
  takes about 1.5–2 s to arrive from Fish Audio.
- **Beep** plays a short test tone on BMO's speaker.
- **Volume:** the slider under the Say box sets BMO's speaker volume, from 0 (silent) to 100. When you let go,
  BMO beeps at the new level. The setting is saved on the board, so it survives a restart. It covers
  everything from the speaker: the voice, the giggle and laugh, and beeps. The mouth still moves at any volume.
- **LED brightness:** the 💡 slider under the volume dims the external mood LED (GPIO 18), from 5% to 100%.
  It is a percentage of the normal brightness and never turns the LED off. It changes live as you drag and is
  saved on the board.
- **LED colour flash:** tap red, blue, green or yellow in the 🎨 row, or the rainbow circle to pick any colour. The mood LED
  flashes it for 5 seconds, then goes back to the mood colour. **Flash** repeats the last one. It follows the 💡 brightness slider and does nothing during a
  duel. The timing is `FLASH_MS` and `FLASH_HALF_MS` in `BMO.ino`. Also as a URL: `http://bmo.local/api/flash?c=FF8000`.
- It only ever uses the **free** model (`s3-pro-free`). If the key is wrong or the free limit is reached, the
  face talks silently and the page says why.

**Talking from the page:**


- **Say something:** type your own text (up to 240 characters) and tap **Say**. Or pick a line from the
  **Quick phrases** dropdown: BMO says it straight away, with no need to tap Say, and the Say box is left alone. The face lip-syncs the words. The phrases are the `PHRASES` list in `web_page.h`.
  There are no captions on the screen; set `TALK_CAPTIONS 1` in `talk.h` to turn them back on. **Stop** cuts it off.
- **Faces:** tap any of the 25 expressions to show it. The current face is highlighted.
- **Fun:** Poke (BMO giggles, then laughs), start a Duel, switch Theme (mint / glow), or **Sleep** (the button
  turns into **Wake** while BMO sleeps; see Bedtime below).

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

The shapes are in `FACE_VISEMES` in `face.h`. When the voice plays on BMO's speaker, the letter timing is
stretched to the clip's length, and the mouth also follows how loud the speaker is: it shuts below
`TALK_QUIET` (in `talk.h`) and opens when the voice is loud.

## Controls

**BOOT button (GPIO 9)**

| Press | Action |
|---|---|
| Short press | Poke: BMO giggles, then laughs |
| Double press | Start a duel and play it yourself |
| Long press | Cycle backlight brightness. During a duel: quit the duel |
| During a duel | Press at **DRAW!** to shoot. Pressing before DRAW! is a foul |

**Serial (115200 baud)**

| Key | Action |
|---|---|
| `g` | Start a duel (Rebecca vs Darren, both computer-played) |
| `G` | Start a duel as the player (you take Rebecca's place, on the left) |
| `n` | Poke (giggle, then laugh) |
| `T` | Say a test sentence |
| `b` | Test beep on the speaker |
| `W` | Print the WiFi address, the time and whether BMO is asleep |
| `t` | Switch colour theme (mint / glow) |
| `Q` | Go to sleep (any other face key wakes BMO) |
| `0`–`9`, `A`–`P` (no `G`) | Show an expression by index (see below) |
| `s` | Dump the frame as raw RGB565 after a `FRAME` marker |

## Expressions

Neutral is BMO's resting face, shown about 95% of the time. After any other expression (1–3 s), it goes back
to neutral for 30 s (`FACE_NEUTRAL_MIN_MS` / `FACE_NEUTRAL_MAX_MS` in `face.h`), then picks the next one at
random (weighted by `FACE_WEIGHTS`). It keeps blinking and looking around while neutral.

**Poke** (BOOT button or the `n` key): BMO giggles ("hee-hee-hee-hee") with the
Happy face, then laughs ("ha-ha-ha-ha-haaa") with the Laugh face. The mouth opens with each syllable. The
giggle and laugh are made on the board (`audioGiggleLaugh()` in `audio.h`), so they work without the phone
or the internet, and the pitch varies a little each time.

The code under each face is the serial key that shows it.

| | | | | |
|:---:|:---:|:---:|:---:|:---:|
| <img src="images/faces/neutral.png" alt="Neutral face" width="120"><br>`0` Neutral | <img src="images/faces/smile.png" alt="Smile face" width="120"><br>`1` Smile | <img src="images/faces/happy.png" alt="Happy face" width="120"><br>`2` Happy | <img src="images/faces/content.png" alt="Content face" width="120"><br>`3` Content | <img src="images/faces/surprised.png" alt="Surprised face" width="120"><br>`4` Surprised |
| <img src="images/faces/smirk.png" alt="Smirk face" width="120"><br>`5` Smirk | <img src="images/faces/sad.png" alt="Sad face" width="120"><br>`6` Sad | <img src="images/faces/sleepy.png" alt="Sleepy face" width="120"><br>`7` Sleepy | <img src="images/faces/wink.png" alt="Wink face" width="120"><br>`8` Wink | <img src="images/faces/love.png" alt="Love face" width="120"><br>`9` Love (heart eyes) |
| <img src="images/faces/laugh.png" alt="Laugh face" width="120"><br>`A` Laugh | <img src="images/faces/dizzy.png" alt="Dizzy face" width="120"><br>`B` Dizzy | <img src="images/faces/meh.png" alt="Meh face" width="120"><br>`C` Meh | <img src="images/faces/angry.png" alt="Angry face" width="120"><br>`D` Angry (gritted teeth) | <img src="images/faces/shocked.png" alt="Shocked face" width="120"><br>`E` Shocked |
| <img src="images/faces/whistle.png" alt="Whistle face" width="120"><br>`F` Whistle | <img src="images/faces/skeptical.png" alt="Skeptical face" width="120"><br>`H` Skeptical | <img src="images/faces/cry.png" alt="Cry face" width="120"><br>`I` Cry | <img src="images/faces/nervous.png" alt="Nervous face" width="120"><br>`J` Nervous | <img src="images/faces/excited.png" alt="Excited face" width="120"><br>`K` Excited (star eyes) |
| <img src="images/faces/silly.png" alt="Silly face" width="120"><br>`L` Silly (one eye shut, tongue) | <img src="images/faces/delight.png" alt="Delight face" width="120"><br>`M` Delight (dome mouth) | <img src="images/faces/grin.png" alt="Grin face" width="120"><br>`N` Grin (with tongue) | <img src="images/faces/cheer.png" alt="Cheer face" width="120"><br>`O` Cheer (top and bottom teeth) | <img src="images/faces/scared.png" alt="Scared face" width="120"><br>`P` Scared (tremble marks) |
| <img src="images/faces/asleep.png" alt="Asleep face" width="120"><br>`Q` Asleep (bedtime) | <img src="images/faces/horror.png" alt="D: face" width="120"><br>`R` D: (horror, the whole screen) | | | |

The face background colour is the first value in the MINT row of `FACE_THEMES` in `face.h`.
It is currently RGB 215, 255, 220.

## Bedtime

BMO sleeps from **7 pm to 5 am**. It gets the time from the internet over WiFi when it starts up. In hotspot
mode there's no internet, so it doesn't know the time and stays awake.

<p align="center">
  <img src="images/faces/asleep.png" alt="BMO asleep, with floating Zzz" width="320">
</p>

**While asleep:**

- **Face:** eyes shut, a small mouth that opens and closes slowly as it breathes, and "z z Z" floating up
  beside its head.
- **Screen and LED:** the backlight dims to its lowest level, and the LEDs do the white breathing pulse.
- **Quiet:** no automatic duels and no face changes.

**Waking and sleeping:**

- At bedtime, a **poke**, **Say**, picking a **face** or starting a **duel** wakes BMO for **5 minutes**
  (`BMO_WAKE_MS`). After that it goes back to sleep.
- The page's **Sleep** button puts BMO to sleep at any time, day or night. It stays asleep until you tap
  **Wake**, poke it, or 5 am comes. The **Asleep** face tile and the `Q` serial key do the same.
- At 5 am it wakes up on its own.

Settings at the top of the bedtime section in `BMO.ino`:

| Setting | Value | What it does |
|---|---|---|
| `SLEEP_START_H` | 19 | Bedtime hour (24-hour clock) |
| `SLEEP_END_H` | 5 | Wake-up hour |
| `BMO_TZ` | `"MST7"` | Time zone. Arizona is MST all year. For Pacific time with daylight saving, use `"PST8PDT,M3.2.0,M11.1.0"` |
| `BMO_WAKE_MS` | 5 minutes | How long BMO stays up when woken at bedtime |

## Mood LED

There are two LEDs, and both show the mood colour:

- the on-board WS2812 on **GPIO 8**: kept **off** (set `ONBOARD_LED 1` in `BMO.ino` to light it too)
- an external WS2812B/SK6812 mini LED on **GPIO 18**, at 3x the on-board brightness (`MOOD_GAIN`), except the neutral breathing light, which is the same on both
  - dim it from the phone page with the 💡 slider (5–100 %, never off; saved as `led` in Preferences)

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
| Neutral, asleep, and any face without its own colour | Old Apple laptop sleep pulse: warm white, about 12 breaths a minute. Peaks at 50% brightness on both LEDs (`BREATH_MAX` in `BMO.ino`) and never goes out: the bottom of each breath is a faint 6% of the peak (`BREATH_MIN`) |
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

All parts share the board's **GND**. The mood LED, the speaker amp and the external USB-C port are fitted. If you use
other pins than the ones below, update the code and this README.

### Board header

<p align="center">
  <img src="images/esp32-c6-lcd-1.47-pinout.png" alt="Waveshare ESP32-C6-LCD-1.47 header pinout" width="640">
</p>

The picture shows the board from the back, with the USB-C port at the top.

| Header pin | Used for |
|---|---|
| **5V** (left) | Mood LED power, and VBUS from the external USB-C port |
| **GND** (left) | Ground for the LED, the amp and the external USB-C port |
| **3V3 (OUT)** (left) | Amp power (Vin and GAIN) |
| **GP18** (right) | Mood LED data |
| **GP19** (right) | Amp BCLK |
| **GP20** (right) | Amp LRC |
| **GP23** (right) | Amp DIN |
| **GP12** (right) | External USB-C port D− |
| **GP13** (right) | External USB-C port D+ |

Header pins to leave alone:

- **GP4, GP5:** used by the SD card slot.
- **GP12, GP13:** the USB data lines. Use them only for the external USB-C port (below). Anything else on
  them breaks USB flashing and the serial monitor.
- **GP9:** the BOOT button. It decides the boot mode at power-up.
- **TX, RX:** UART0.

Free for later: **GP0–GP3** (these can also read analog values).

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

### Speaker amp

<p align="center">
  <img src="images/max98357a-pinout.png" alt="MAX98357A I2S amp board (HW-792) with its pins labelled" width="480">
</p>

The pins along the bottom edge, from left to right, are **LRC, BCLK, DIN, GAIN, SD, GND, Vin**. The
speaker wires go in the green screw terminal at the top.

| Pin | What it does |
|---|---|
| VIN | Power in, 2.5–5.5 V |
| GND | Ground |
| SD | Shutdown control, active low. Leave it open to keep the amp on |
| GAIN | Gain select. 9 dB when left open (see the GAIN table under Sound below) |
| DIN | I2S data in |
| BCLK | I2S bit clock in |
| LRC | I2S left/right clock in |

```
  Waveshare ESP32-C6                      MAX98357A board (HW-792)
 +------------------+                    +------------------------------+
 |          GPIO 20 o--------------------o LRC                          |
 |          GPIO 19 o--------------------o BCLK          screw          |
 |          GPIO 23 o--------------------o DIN           terminal       |
 |                  |             +------o GAIN  (6 dB)      [ + ] o----+---+
 |                  |             |      o SD    (open)      [ - ] o----+-+ |
 |              GND o-------------|------o GND                          | | |
 |              3V3 o-------------+------o Vin                          | | |
 +------------------+                    +------------------------------+ | |
                                                                    +-----+-+-+
                                                                    |     - + |
                                                                    |  R0812  |
                                                                    | speaker |
                                                                    +---------+
```

What the board's schematic shows (it explains the wiring above):

<p align="center">
  <img src="images/max98357a-schematic.png" alt="MAX98357A breakout board schematic" width="640">
</p>

- **SD** has a 1 MΩ pull-up to VDD on the board. Left open, the amp is on and plays the average of the
  left and right channels, which is right for one speaker. Pulling SD to GND turns the amp off.
- **GAIN** is left open on the board, which gives 9 dB. Tying it to Vin (3V3) gives 6 dB.
- **Power filtering is on the board** (10 µF, 0.1 µF and 470 pF on VDD), so no extra capacitors are needed.
- **Outputs:** OUTP and OUTN each pass through a ferrite bead to the + and − screw terminals, with a small
  capacitor to GND on each side to filter radio noise. The outputs are still bridged: never wire either
  terminal to GND.

### External USB-C port (fitted)

A USB-C socket on the case, wired to the chip's built-in USB pins. It does everything the board's own
USB-C port does: flashing, the serial monitor and power. No code change is needed.

```
  USB-C socket breakout                     Waveshare ESP32-C6 header
 +------------------------+                +------------------+
 |                        |                |                  |
 |                     D- o----------------o GP12             |
 |                     D+ o----------------o GP13             |
 |                        |                |                  |
 |                   VBUS o----------------o 5V               |
 |                    GND o----------------o GND              |
 |                        |                |                  |
 |  CC1 --[5.1k]--+       |                +------------------+
 |  CC2 --[5.1k]--+-- GND |
 |                        |
 +------------------------+
   (most breakouts already have the two 5.1 kΩ CC resistors)
```

- **D− to GP12, D+ to GP13.** If they're swapped nothing is damaged, but the computer won't see the board.
- **CC resistors:** a bare USB-C socket needs a **5.1 kΩ resistor from CC1 to GND and another from CC2 to
  GND**. Without them a USB-C to USB-C cable gives no power. Most breakouts have them built in (small
  resistors marked "512").
- **Keep the data wires short** (a few cm) and twisted together, or flashing and the serial monitor can be
  unreliable.
- **Use one USB port at a time.** The board's own USB-C port is wired to the same pins. With cables in both,
  the data lines clash and the two 5 V supplies push against each other.

### Connection list

| From | To | Notes |
|---|---|---|
| Board **GPIO 18** | 330 Ω resistor → LED **DIN** | Put the resistor close to the LED |
| Board **5V (VBUS)** | LED **5V** | Add a 1N4148 diode (stripe toward the LED) only if the LED flickers or stays dark |
| Board **GND** | LED **GND** | |
| Board **GPIO 19** | Amp **BCLK** | Bit clock |
| Board **GPIO 20** | Amp **LRC** | Word select (left/right clock) |
| Board **GPIO 23** | Amp **DIN** | Audio data |
| Board **3V3** | Amp **Vin** and amp **GAIN** | 3.3 V and low gain keep it gentle on the small speaker |
| Board **GND** | Amp **GND** | |
| Amp **SD** | Nothing | Left open, the board's pull-up keeps the amp on |
| Amp screw terminal **+ / −** | Speaker tabs | Polarity doesn't matter for one speaker |
| Board **GP12** | USB-C socket **D−** | USB data |
| Board **GP13** | USB-C socket **D+** | USB data |
| Board **5V** | USB-C socket **VBUS** | Power in from the cable |
| Board **GND** | USB-C socket **GND** | |

Tips:

- Keep all grounds joined: board, LED, amp and USB-C socket.
- The amp's outputs are bridged, so the **− terminal is not ground**. Wire the speaker only between the
  + and − terminals, and never connect either one to GND.
- Solder a short wire to each of the speaker's gold spring tabs, quickly. They sit in a plastic frame that melts easily.
- Avoid GPIO 9 (BOOT button and boot mode) and the display, SD card and USB pins listed below (the SD card has nothing to do with the amp's SD pin).

## Pins in use

| GPIO | Use |
|---|---|
| 6, 7 | Display MOSI, SCLK |
| 14, 15, 21, 22 | Display CS, DC, RST, backlight |
| 4, 5 | SD card (CS, MISO) |
| 8 | On-board WS2812 (kept off) |
| 9 | BOOT button |
| 12, 13 | USB (the board's own USB-C port and the external USB-C socket) |
| 18 | External mood LED |
| 19, 20, 23 | Speaker amp (I2S BCLK, LRC, DIN) |

WiFi uses about 50 KB of RAM. That is why `flushRect()` sends rectangles through a small 16 KB buffer
in strips instead of a full-screen copy.

## Sound (BMO voice)

**Status:** working. The board plays a short two-note chirp at boot to show the speaker works. The code is
in `audio.h`.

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

### How it works

1. You type text on the phone page (http://bmo.local).
2. The phone asks the **Fish Audio API** for the BMO voice (`reference_id` `323847d4c5394c678e5909c2206725f6`,
   free model `s3-pro-free`) as raw 16 kHz 16-bit audio (`format: pcm`). The key stays on the phone.
   (It used to ask for MP3, but iPhone Safari cut decoded MP3s off after about a second.)
3. The phone evens out the loudness and turns the audio into 16 kHz 8-bit mu-law (8 KB per second).
4. The phone sends that to the board in 0.25 s chunks (`POST /api/audio`). Each chunk starts with a 4-byte
   clip id and a 1-byte "last chunk" flag. These go in the body because the board's web server doesn't read
   the URL's `?` settings for raw uploads. The board holds up to 2 s in a ring buffer. When the buffer is
   full, the phone waits and sends the next chunk later.
5. A background task on the board (`audioTask` in `audio.h`) starts playing once 0.3 s has arrived. It decodes
   the samples and feeds them to the amp over I2S, so the face keeps animating meanwhile. It also measures the
   loudness for the mouth.
6. **Lip-sync:** the mouth's letter timing runs on the speaker's own clock: how much of the clip has
   actually played (`audioPlayedMs()`), not a separate timer. It can't drift behind the voice, and it pauses
   if WiFi stalls the sound. The line ends when the sound ends.
7. **Stop** on the page, a duel, or a new line cuts the sound off at once. If the phone stops sending for
   3 s, the board plays what it has and stops.
8. If Fish Audio fails, the face talks silently and the page says why.

Settings in `audio.h`:

| Setting | Value | What it does |
|---|---|---|
| `AUDIO_VOLUME_DEFAULT` | 60 | Starting volume (0–100) until you move the page's volume slider. The slider's setting is saved on the board |
| `AUDIO_RING` | 32768 | Buffer size in bytes (2 s) |
| `AUDIO_PREBUF` | 4800 | Bytes to collect before playing starts (0.3 s) |

Later, common lines ("Hi friend!", giggles, "Draw!", "I win!") can be made into clips ahead of time and stored
in flash. They would play instantly with no internet, for automatic reactions like pokes and duels.

### Fish Audio setup

- Create an API key on fish.audio under API keys (developer settings). It starts with `sk-fish-`.
- Paste it into the phone page (gear → BMO voice). It's kept only in that phone's browser storage, never on the board.
- Only use the official API key. **Don't** use the bearer token from the fish.audio website's network requests;
  that's your login session.
- Each sentence uses Fish Audio credits.
- The BMO voice is a community clone of a real voice actor. Keep it to this personal gadget and check the
  model's terms before sharing recordings.

Test the voice from a Mac (it plays through the Mac speakers). Paste the key when asked; it isn't saved:

```sh
read -rs "FISH_API_KEY?Fish key: "; echo
curl -sS https://api.fish.audio/v1/tts \
  -H "Authorization: Bearer $FISH_API_KEY" -H "Content-Type: application/json" -H "model: s3-pro" \
  -d '{"text":"Hi friend! Who wants to play video games?","reference_id":"323847d4c5394c678e5909c2206725f6","format":"wav","sample_rate":16000}' \
  -o bmo.wav && afplay bmo.wav
```

### Memory

The board never opens a secure connection itself (the phone talks to Fish Audio), so the audio only needs a
32 KB ring buffer and a 4 KB chunk buffer. Audio is streamed to the amp in small chunks rather than stored whole.
