# BMO Fan Art Desk Buddy – Animated Face, ESP32-C6 1.47" LCD

A palm-sized, fan-made BMO with an animated screen. The face blinks, looks around and changes expression on its own, and a mood LED changes color to match. You can control it from your phone over WiFi. The case is 50 × 22 × 61 mm, with a magnetic back lid.

## Code, wiring and build guide

**GitHub: https://github.com/djmason9/BMO**

The README has the firmware, wiring diagrams, pin list and WiFi setup steps.

## Electronics

- 1 × Waveshare ESP32-C6-LCD-1.47 (non-touch; screen and WiFi built in)
- 1 × MAX98357A I2S amp board
- 1 × small 8 Ω speaker, 1 W or less (I used R0812R21AS)
- 1 × WS2812B or SK6812 mini LED on a small PCB
- 1 × 330 Ω resistor for the LED data wire (300–470 Ω is fine)
- 1 × USB-C socket breakout (data + power)
- 2 × 5.1 kΩ resistors, only if your USB-C breakout doesn't have them
- 1 × 1N4148 diode, optional, only if the LED flickers or stays dark

## Magnets

- 4 × 4 mm × 3 mm disc magnets (case corners)
- 4 × 5 mm × 1.5 mm disc magnets (back lid corners)

Check that each pair attracts before gluing.

## Wire and supplies

- About 1 m of 26–30 AWG hook-up wire (silicone stranded is easiest)
- 1.5–2 mm heat-shrink tubing
- Solder and a fine-tip soldering iron
- Super glue or epoxy

## Wiring at a glance

- Mood LED: DIN to GPIO 18 through the 330 Ω resistor, plus 5V and GND
- Amp: BCLK to GPIO 19, LRC to GPIO 20, DIN to GPIO 23, Vin and GAIN to 3V3, GND to GND
- Speaker: amp + and − screw terminals only. Never connect either one to GND
- USB-C: D− to GP12, D+ to GP13, VBUS to 5V, GND to GND

## Printed parts

- Teal: case, back lid, left arm, right arm, 2 × leg
- Yellow: D-pad, small round button
- Red: large round button
- Blue: diamond button
- Black: letters B and M, shoulders, slot cover
- Clear or translucent: LED lens

Unofficial fan art. Not affiliated with or endorsed by the Adventure Time rights holders.
