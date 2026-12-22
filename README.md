# WS2812 Strip Controller

[![CI](https://github.com/asmalx/ws2812-strip-controller/actions/workflows/ci.yml/badge.svg)](https://github.com/asmalx/ws2812-strip-controller/actions/workflows/ci.yml)

Firmware for an **ESP8266 / ESP8285** board. It drives a **WS2812(B)** LED strip with slow,
smooth color effects that use Perlin noise. You change the settings from your phone: the board
starts its own Wi-Fi network, and the settings page opens when you connect.

![The fireworks effect on a 99-LED strip](docs/mode-fireworks.png)

*The `fireworks` effect on 99 LEDs, made with the [emulator](#emulator). See all effects in [Effects](#effects).*

## Contents

- [Quick start](#quick-start)
- [Hardware](#hardware)
- [Build and flash](#build-and-flash)
- [Use the controller](#use-the-controller)
- [Effects](#effects)
- [Emulator](#emulator)
- [Add a new effect](#add-a-new-effect)
- [Tests](#tests)
- [CI/CD and releases](#cicd-and-releases)
- [How it works](#how-it-works)
- [Project layout](#project-layout)

## Quick start

```bash
pip install -r requirements-dev.txt   # PlatformIO and gcovr
cp secrets.ini.example secrets.ini    # then set your Wi-Fi password in secrets.ini
pio run -t upload                     # build and flash (ESP32-C3; ESP8266: -e esp8266)
```

Connect your phone to the `LED-Config` Wi-Fi network. The settings page opens.

## Hardware

| Item | Notes |
|------|-------|
| Board | **ESP32-C3** (for example "C3 Super Mini"), env `esp32c3`, the default. Or an **ESP8285/ESP8266** module (ESP-01M, ESP-M3), env `esp8266`. For another board of the same chip, change `board` in `platformio.ini`. |
| LEDs | WS2812 or WS2812B strip. The default is **99 LEDs** (`LED_COUNT` in `src/main.cpp`, maximum 255). |
| Data pin | ESP32-C3: **GPIO10** (change `-DLED_PIN=10` in `platformio.ini`; do not use GPIO2, 8, 9, 18, 19). ESP8266: **GPIO3 (RX0)**; the NeoPixelBus DMA method always uses this pin. |
| Power | 5 V. One LED uses up to 60 mA at full white. The effects use much less. |

Wiring:

```
5V supply (+) ──┬──────────────────── LED strip 5V
                └── 3.3V regulator ── ESP VCC
5V supply (−) ──┬──────────────────── LED strip GND
                └──────────────────── ESP GND
ESP data pin ────── 330 Ω ─────────── LED strip DIN   (C3: GPIO10, ESP8266: GPIO3)
```

On a C3 Super Mini, you can feed the 5 V supply into the **5V** pin; the board has its own 3.3 V regulator.
Do not connect USB and the 5 V supply at the same time.

Important:

- Connect the ESP ground to the strip ground.
- Put a 500–1000 µF capacitor across the strip power input.
- A 3.3 V data signal usually works. For long data wires, add a level shifter (for example 74AHCT125).
- ESP8266: GPIO3 is also the serial RX pin. You cannot use `Serial` when the strip operates.
  If flashing fails, disconnect the strip data wire during the upload.
- ESP32-C3 Super Mini: many of these boards have a weak antenna, so the firmware sets the Wi-Fi power to 8.5 dBm.

## Build and flash

You need [PlatformIO](https://platformio.org/) (command line or the VS Code extension).
To get the same tool versions as CI, run `pip install -r requirements-dev.txt`.

1. Set the Wi-Fi name and password:

   ```bash
   cp secrets.ini.example secrets.ini
   ```

   Edit `secrets.ini`. The password must have 8 to 63 characters.
   Git ignores `secrets.ini`, so your password does not go into the repository.
   If there is no `secrets.ini`, the build shows a warning and uses the placeholder password `change-me-please`.

2. Build and flash. The default board is the ESP32-C3 (`default_envs` in `platformio.ini`):

   ```bash
   pio run                      # build only
   pio run -t upload            # build and flash
   pio device monitor           # serial monitor (C3: 115200 baud)
   pio run -e esp8266 -t upload # the ESP8266 board
   ```

   In VS Code: select the env in the PlatformIO toolbar (bottom bar, "Default (…)" or "env:esp32c3"),
   then press **Upload** (→) and **Serial Monitor** (plug).

   - **ESP32-C3:** flash over the USB-C port of the board. No adapter is needed.
     If the upload does not start, hold the **BOOT** button, press and release **RESET**
     (or plug in the USB cable), then release BOOT and try again.
   - **ESP8266:** use a USB–serial adapter. Connect GPIO0 to GND and reset the board before the upload.

The firmware file is `.pio/build/<env>/firmware.bin`.

## Use the controller

1. Supply power to the board. It starts a Wi-Fi network with the name and password from `secrets.ini`
   (default name: `LED-Config`).
2. Connect your phone or computer to this network. The settings page opens automatically.
   If it does not open, go to <http://192.168.4.1/>.
3. Change the settings. Each change applies immediately.

| Setting | Range | Default | What it does |
|---------|-------|---------|--------------|
| Color change time | 1–1800 s | 300 s | Time for the main color to move to the next random color. |
| Mode time | 1–7200 s | 6000 s | Time that each checked mode stays on. Then the next checked mode starts. |
| Random variation | 0–100 % | 0 % | When the cycle starts a mode, its settings get random values near your values. 0 % = your values. 100 % = fully random. The random values always stay in a range that looks good for each setting. **Show** and a moved slider use your values. The card of the mode on the strip shows the values in use now (*now …*). |
| Modes | one card for each mode | all modes | The checkbox puts the mode in the cycle. One mode always stays checked. **Show** starts the mode now. Open the card to change the settings of the mode (see [Effects](#effects)). The mode on the strip has a green *now* mark. |

Each mode has its own settings. For example, each noise mode has its own speed: 0.01–50 rows/s, default 5 rows/s.
The speed slider is logarithmic, so you can set very slow speeds. The strip always shows 50 frames per second,
so slow movement is smooth.

**Board button (ESP32-C3).** A press of the **BOOT** button starts the next checked mode with random settings,
as the mode cycle does (see *Random variation*). With only one checked mode, the same mode gets new random settings.
The blue LED of the board blinks once. Do not hold BOOT when you connect the power: then the board starts in flash mode.
Other boards: set `-DBUTTON_PIN=n` (button to GND) and optionally `-DSTATUS_LED_PIN=n` in `platformio.ini`.

The settings are in RAM only. They go back to the defaults when the power goes off.

### HTTP API

| Request | Result |
|---------|--------|
| `GET /` | The settings page. |
| `GET /state` | The settings as JSON (see below). |
| `GET /set?cp=&mp=&var=&mask=` | Changes the settings that you send: `cp` color change time, `mp` mode time, `var` random variation (%), `mask` modes in the cycle. |
| `GET /set?mode=N&p0=&p1=...&p5=` | Changes the settings of mode N (0 = first mode). `p0` is its first setting. |
| `GET /set?show=N` | Starts mode N now and puts it in the cycle. |

Values outside the range change to the nearest limit. Unknown modes and settings have no effect.
`mask` is a bit field: 1 = mode 1, 2 = mode 2, 4 = mode 3, and so on. For example, `mask=5` enables modes 1 and 3.

`/state` example (shortened):

```json
{"colorPeriodSec":300,"modePeriodSec":6000,"variation":0,"modesMask":524287,"mode":0,"live":[500,47,0],
 "modes":[{"name":"clouds","params":[{"name":"speed (rows/s)","min":1,"max":5000,"decimals":2,"value":500,"log":true}, ...]},
          {"name":"fireworks","params":[{"name":"sparks","min":3,"max":30,"decimals":0,"value":12}, ...]}, ...]}
```

`mode` is the mode on the strip now. `live` has the values of its settings in use now (with random variation, they
are not the same as `value`). `"log":true` marks a setting with a wide range: the page shows a logarithmic slider for it.
A speed of the noise is in 1/100 rows per second (500 = 5 rows/s).
A setting value is an integer; `decimals` only changes how the page shows it (value 22 with 1 decimal is 2.2).

## Effects

The settings of each mode are on its card on the settings page. The main color moves slowly to a new random
color (see *Color change time*); many modes use it.

| # | Name | What you see | Settings |
|---|------|--------------|----------|
| 1 | `clouds` | Bright colors near the main color move along the strip. With *pale areas*, some areas are pale or almost white. | speed (rows/s), color spread (deg), pale areas (%) |
| 2 | `bicolor` | The main color and its opposite color. Dark gaps separate them. | speed (rows/s), dark gaps |
| 3 | `fireworks` | A rocket with a white head and a yellow–red tail flies up, slows down and explodes. The sparks fly apart, flash white, change to a color, crackle and go out. | launch gap (s), sparks, spark speed (LED/s), spark drag |
| 4 | `fire` | Flames grow from glowing embers. 2 flames: a fireplace in the middle of the strip. Many flames: a row of candles. Drafts make all flames flicker hard. | cooling, sparking, flames, flicker (%), drafts (/s) |
| 5 | `raindrops` | Drops fall on dark water. Each drop makes two rings that move out and fade. | drops per second, ring speed (LED/s), ring life (s) |
| 6 | `twinkle` | Lights that blink. Colors 0: yellow-green fireflies; each blink pushes the clocks of near fireflies, so they slowly blink together (*sync*). Colors 1–3: holiday lights in warm white, near the main color, or many colors. | sync, reach (LEDs), lights (%), period (s), fade in (%), colors |
| 7 | `thunderstorm` | Dark clouds. Sometimes lightning flickers through them: 2–5 fast flashes with ragged edges, and the clouds light up. | strike gap (s), afterglow (s), cloud speed (rows/s) |
| 8 | `meteors` | Bright meteors fly over the strip. Their tails break up into sparkles. | meteors per second, max speed (LED/s) |
| 9 | `lava lamp` | Soft blobs of wax move slowly, join together and split again. | speed |
| 10 | `pendulum wave` | Each LED is a pendulum with a slightly different length. They make waves, groups and chaos, and after one cycle they are all in step again. | cycle (s), first swings |
| 11 | `ocean shore` | Waves roll to the beach at the end of the strip, break into white foam, and the foam flows back. | set gap (s), wave speed (LED/s) |
| 12 | `cell division` | A reaction–diffusion model: a cell grows and divides again and again until the strip is full. Then all cells but one die, and it starts again. | steps per second |
| 13 | `bouncing` | Balls pop up from the bottom, fall and bounce lower each time. With low *bounce*, many balls, *pan* glow and *white*: popcorn. | balls, gravity (LED/s2), bounce (%), pops (/s), pan, white (%) |
| 14 | `aurora` | Green, teal and violet curtains of light drift, fade in and out, and shimmer. | curtains (per 100 LEDs), drift (LED/s), shimmer (%), width (LEDs) |
| 15 | `heartbeat` | "Lub-dub" pulses move from the middle to the ends, and the strip glows a little with each beat. | beats per minute, pulse speed (LED/s), pulse width (LEDs), glow (%), color |
| 16 | `drip` | A drop grows at the top, falls, and splashes droplets at the bottom, where a puddle glows. | grow time (s), gravity (LED/s2), splash droplets |
| 17 | `sand pile` | Grains fall and stack in colored layers. When the strip is full, the sand runs out and it starts again. | grains/s per 100 LEDs, gravity (LED/s2), grains per layer, color spread (deg) |
| 18 | `automaton` | Each LED is a cell of an elementary cellular automaton (rules 30, 90, 110, 184 and others). The rows grow along the strip; old cells change color. It restarts when the pattern dies or repeats. | rule, steps per second, cells on (%) |
| 19 | `day and night` | Night with stars, a red sunrise, a day with a sun and soft clouds, a sunset. A long cycle works as a wake-up light. | cycle (s), stars (%), sun size (LEDs), clouds (%), cloud speed (rows/s) |

The random variation picks values only in a range that looks good. The ranges are in the code of each mode
(`lib/effects/src/modes/`, the last two numbers of each setting).

<details><summary>Previews (8 s each, default settings)</summary>

**1. `clouds`**

![The clouds effect](docs/mode-clouds.png)

**2. `bicolor`**

![The bicolor effect](docs/mode-bicolor.png)

**3. `fireworks`**

![The fireworks effect](docs/mode-fireworks.png)

**4. `fire`**

![The fire effect](docs/mode-fire.png)

**5. `raindrops`**

![The raindrops effect](docs/mode-raindrops.png)

**6. `twinkle`**

![The twinkle effect](docs/mode-twinkle.png)

**7. `thunderstorm`**

![The thunderstorm effect](docs/mode-thunderstorm.png)

**8. `meteors`**

![The meteors effect](docs/mode-meteors.png)

**9. `lava lamp`**

![The lava lamp effect](docs/mode-lava-lamp.png)

**10. `pendulum wave`**

![The pendulum wave effect](docs/mode-pendulum-wave.png)

**11. `ocean shore`**

![The ocean shore effect](docs/mode-ocean-shore.png)

**12. `cell division`**

![The cell division effect](docs/mode-cell-division.png)

**13. `bouncing`**

![The bouncing effect](docs/mode-bouncing.png)

**14. `aurora`**

![The aurora effect](docs/mode-aurora.png)

**15. `heartbeat`**

![The heartbeat effect](docs/mode-heartbeat.png)

**16. `drip`**

![The drip effect](docs/mode-drip.png)

**17. `sand pile`**

![The sand pile effect](docs/mode-sand-pile.png)

**18. `automaton`**

![The automaton effect](docs/mode-automaton.png)

**19. `day and night`**

![The day and night effect](docs/mode-day-and-night.png)

</details>

To make a preview again, run this command in `tools/emulator`:
`python3 -m ledemu --modes "lava lamp" --mode-period 3600 --color-period 20 export --seconds 8 --out ../../docs/mode-lava-lamp.png`.

## Emulator

The emulator shows the effects on your computer. It compiles the firmware code in `lib/effects`
and calls it from Python. Thus the colors are the same as on the strip.

You need Python 3.10 or later with tkinter, and `g++`. You do not need `pip install`.

```bash
cd tools/emulator
python3 -m ledemu                                       # open the live window
python3 -m ledemu --modes clouds,bicolor --mode-period 5 # start with other settings
python3 -m ledemu --web                                 # also serve the device settings page
python3 -m ledemu export --seconds 10 --out effect.png  # save an animation (animated PNG)
python3 -m ledemu --help                                # all options
```

The window shows the strip as it looks in real life. The controls are the same as on the settings page, plus:

- **Time scale**: runs the simulation faster, so you can see slow color changes.
- **Modes in the cycle**: the same checkboxes as on the settings page.
- **Show now**: starts a mode now, like the **Show** button.
- **Next (board button)**: starts the next checked mode with random settings, like the BOOT button of the board.
- **Source**: selects the firmware modes or a Python prototype effect.
- **Mode settings**: sliders for the settings of the mode on the strip (or of the selected prototype).
- **Space**: pauses and continues.

With `--web`, the emulator also serves the settings page of the device on <http://127.0.0.1:8000/>
(use `--web 9000` for another port). It is the same page (`src/web_page.h`) with the same HTTP API and limits.
When you change a setting on the page, the strip and the controls in the window change too.

### Prototype effects

You can write an effect in Python first (`tools/emulator/ledemu/prototypes/`) and see it in the emulator.
Select it in the **Source** list. When you like it, port it to C++ (see [Add a new effect](#add-a-new-effect)).
`tools/emulator/compare_prototype.py` shows a prototype and its C++ port side by side, as a time-slice image:
`python3 compare_prototype.py "my effect" "my effect" 20 compare.png`.
When the C++ port is good, remove the prototype. `sparkle.py` stays as an example.

## Add a new effect

1. **Make a prototype in Python (optional).** Add a file to `tools/emulator/ledemu/prototypes/`
   and import it in `prototypes/__init__.py`. For an effect that uses only the noise, the main color and the time,
   write a function:

   ```python
   from ..modes import Frame, hsv, prototype

   @prototype("my effect")
   def my_effect(f: Frame) -> list:
       return [hsv(f.hue + f.coarse[i] // 16, 255, 200) for i in range(f.led_count)]
   ```

   For an effect with a state (particles, physics), write a subclass of `Effect` with `start()` and `draw()`,
   and put the settings to tune in `PARAMS`. See `prototypes/sparkle.py`.

   Run `python3 -m ledemu` and select "my effect" in the **Source** list.

2. **Write it in C++.** Add a file to `lib/effects/src/modes/` with a render function and its `Mode`:

   ```cpp
   #include "kit.h"

   namespace
   {
   void render(const Frame &f, Rgb *out)
   {
       for (uint8_t i = 0; i < f.ledCount; i++)
           out[i] = hsvToRgb(wrapHue(f.hue + f.coarse[i] / 16), 255, (uint8_t)f.params[0]);
   }
   } // namespace

   // {name, min, max, default, decimals, flags, random min, random max}
   extern const Mode MY_EFFECT = {"my effect", render, {{"brightness", 10, 255, 200, 0, 0, 120, 255}}};
   ```

   Then add `MY_EFFECT` at the end of the list in `lib/effects/src/modes.cpp`.
   The web page, the emulator and the settings get the new mode and its settings from there.
   You do not change other files. The maximum is 24 modes with up to 6 settings each.

   - **Random min, random max**: the "good" part of the range. The random variation picks values in it,
     so every value in it must look good (the strip is not dark, not washed out, not too fast).
     `0, 0` means the full range `min`..`max`.
   - **Flags**: `PARAM_LOG` gives a logarithmic slider (for a wide range). `PARAM_NOISE_SPEED` makes the setting
     the speed of the noise in `f.coarse` and `f.fine` (1/100 rows/s). Without it, the noise moves at 5 rows/s.

   For an effect with a state, see `modes/fireworks.cpp`: keep the state in static arrays,
   reset it when `f.start` is true, and move it by `f.dtMs`. `modes/kit.h` has integer tools:
   positions in 1/256 LED, light that adds up, random ranges, sine, flame colors.
   Use integer maths only: the ESP8266 has no floating-point unit.

3. **Test it.** Run the tests (see [Tests](#tests)). They run every mode in `MODES` with 1, 10 and 99 LEDs
   and with its settings at the limits, and check that the random ranges are inside the limits.

The Python `Frame` and the C++ `Frame` have the same fields:

| Field | Meaning |
|-------|---------|
| `coarse`, `fine` | Noise values for each LED, 0–4095. `coarse` has large shapes, `fine` has small details. |
| `hue` | Main color, 0–1535 (one full turn of the color wheel). It moves slowly to new colors. |
| `led_count` / `ledCount` | Number of LEDs. |
| `time_ms` / `timeMs` | Time in milliseconds, for effects that change with time (for example, pulses). |
| – / `dtMs` | C++ only: time since the previous frame of this mode (0–100 ms). |
| – / `start` | C++ only: true on the first frame of the mode. Reset the state. |
| – / `params` | C++ only: the values of the mode settings. |
| – / `rng` | C++ only: random source. |

## Tests

The tests run on your computer, not on the board.

```bash
pio test -e native                       # unit tests of lib/effects (Unity)
scripts/coverage.sh                      # unit tests and a coverage report in coverage/index.html
cd tools/emulator && python3 -m unittest # emulator tests
```

- `scripts/coverage.sh` fails if line coverage of `lib/` is less than 90 %.
- Regression tests keep the exact output of each effect. If you change an effect on purpose,
  update the checksums in `test/test_animation/test_main.cpp` and `tools/emulator/tests/test_ledemu.py`.

## CI/CD and releases

GitHub Actions runs for each pull request and for each push to `main`:

| Job | What it does |
|-----|--------------|
| Unit tests and coverage | Runs `scripts/coverage.sh`. Shows the coverage summary on the run page and keeps the HTML report. |
| Emulator tests | Runs the emulator tests. |
| Build firmware | Builds the firmware and keeps `firmware.bin`. |

To make a release, push a version tag:

```bash
git tag v1.0.0
git push origin v1.0.0
```

The release workflow runs CI, builds the firmware and publishes a GitHub release with the `.bin` file.
The release file uses the placeholder Wi-Fi password. For real use, build the firmware with your own `secrets.ini`.

Dependabot checks the GitHub Actions and the Python tools in `requirements-dev.txt` each month.

## How it works

```
             ┌─────────────┐  noise rows  ┌─────────────┐    RGB    ┌──────────────┐
 Lfsr32 ───▶ │ PerlinNoise │ ───────────▶ │  Animation  │ ────────▶ │ NeoPixelBus  │ ──▶ strip
 (random)    │ coarse+fine │   0..4095    │  + MODES    │           │ (DMA, GPIO3) │
             └─────────────┘              └─────────────┘           └──────────────┘
                                                 ▲
                      WebPortal ─────────────────┘ settings
```

- **`Lfsr32`** (`noise.*`) is a 32-bit linear-feedback shift register. It makes random bytes.
- **`PerlinNoise`** (`noise.*`) makes 2-D gradient noise. X is the LED position. Y is time.
  The noise moves along Y in steps of 1/256 row, so the pattern moves smoothly also at very low speeds.
  A smoothstep "fade" curve removes the corners at cell borders, so the movement does not jerk.
  It uses integer maths only (Q12 fixed point). The values are 0–4095.
  The effects add two noise layers: coarse (cell size 42 LEDs) and fine (cell size 11 LEDs).
- **`Animation`** (`animation.*`) moves the noise by *speed × elapsed time*. The speed is the setting
  of the current mode with the flag `PARAM_NOISE_SPEED`, or 5 rows/s if the mode has none. Then the current mode
  (`modes.cpp`, `modes/`) draws the colors. `Animation` also moves the main color and switches the modes. The main color moves the shorter way
  around the color wheel, with a smooth start and a smooth stop.
- **`hsvToRgb()`** (`color.*`) changes hue, saturation and brightness into RGB. It uses integers only.
  The hue scale is 0–1535: 6 sectors of 256 steps.
- **`WebPortal`** (`src/web_portal.*`) operates the Wi-Fi access point, a DNS server that sends all
  names to the board, and the web server.
- **NeoPixelBus** sends the data with DMA. The CPU does not stop interrupts, so Wi-Fi stays stable.

The code in `lib/effects` does not use Arduino. Thus the unit tests and the emulator can use the same code as the firmware.

## Project layout

```
platformio.ini          PlatformIO configuration (esp32c3, esp8266 and native test environments)
secrets.ini.example     template for secrets.ini (Wi-Fi name and password, git-ignored)
requirements-dev.txt    Python tools for build, tests and coverage
lib/effects/src/        effect engine, no Arduino dependency
  noise.*                 random source and Perlin noise
  color.*                 HSV to RGB, hue helpers
  settings.*              user settings and their limits
  modes.*                 Frame, Param, Mode, and the list of modes
  modes/                  the effects, one file each with its settings; kit.h has integer tools
  animation.*             main color movement, mode switching
src/                    ESP8266 / ESP32-C3 code
  main.cpp                configuration, setup(), loop(), frame timing
  web_portal.*            Wi-Fi access point, captive portal, HTTP API
  web_page.h              settings page (HTML)
test/                   unit tests for lib/effects
tools/emulator/         Python emulator: ledemu package (engine, simulation, window, web page,
                        animated PNG export, prototype effects), C interface, tests
scripts/coverage.sh     unit tests and coverage report
docs/                   images for this README
.github/                CI/CD workflows, Dependabot, pull request template
```
