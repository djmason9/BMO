# BMO-QT

A smaller BMO for the **LilyGO T-QT Pro** (ESP32-S3, 0.85" GC9107 128x128 IPS). It is its own
PlatformIO project, separate from the main BMO in the folder above. The main BMO's files are not used
or changed.

## What it has

- The same faces as the main BMO (blinking, looking around, random expressions, both colour themes),
  laid out on the square screen
- Bedtime (asleep 7 pm to 5 am, time from the internet)
- The Quick Draw duel (every 30 s, or play it yourself), laid out for the square screen
- The "BMO is camera!" screen. There's no voice here, so it's started from the Camera tile on the
  page instead of by BMO saying the line
- The Finn's Bath Time screen (three lines on the small screen)
- The phone control page, at **http://bmo-qt.local**: faces, Camera, Bath Time, Duel, Theme, Sleep
  and the WiFi settings

It has no speaker and no mood LED, so the page has no Say / voice box, volume or LED sliders, or
voice settings.

It uses its own names, so both BMOs can be on the same WiFi:

| | Main BMO | BMO-QT |
|---|---|---|
| Page | http://bmo.local | http://bmo-qt.local |
| Setup hotspot | `BMO` | `BMO-QT` |

## Buttons

| Button | Short press | Long press |
|---|---|---|
| Left (GPIO0, BOOT) | Poke (happy, then a laugh). Double press: start a duel and play it | Backlight brightness (in a duel: quit it) |
| Right (GPIO47) | Next face | Switch colour theme |

In a duel, press either button at DRAW! to shoot. While the WiFi setup, camera or Bath Time screen
is up, either button puts it away.

## Build and flash

From this folder:

```
pio run -t upload
pio device monitor
```

If the picture is turned the wrong way in the case, change `PANEL_ROTATION` (0 to 3) in `BMO-QT.ino`.

## Files

| File | What it is |
|---|---|
| `BMO-QT.ino` | Main sketch: display, buttons, bedtime, serial commands |
| `face.h` | Copy of the main face renderer, laid out for 128x128 and drawn 1:1 |
| `duel.h` | Copy of the Quick Draw duel, laid out for 128x128, no LED |
| `camscreen.h` | Copy of the camera screen, laid out for 128x128, started from the page, no sound |
| `bathscreen.h`, `bath_text.h` | Bath Time screen; the lettering is redrawn for 128x128 |
| `web.h`, `web_page.h` | WiFi setup and the phone page, without the voice, volume and LED parts |
| `platformio.ini` | Build settings (same pioarduino platform and GFX Library 1.6.9 as the main BMO) |
