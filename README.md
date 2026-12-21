# WS2812 Strip Controller

[![CI](https://github.com/asmalx/ws2812-strip-controller/actions/workflows/ci.yml/badge.svg)](https://github.com/asmalx/ws2812-strip-controller/actions/workflows/ci.yml)

Firmware for an **ESP8266 / ESP8285** board. It drives a **WS2812(B)** LED strip with slow,
smooth color effects that use Perlin noise. You change the settings from your phone: the board
starts its own Wi-Fi network, and the settings page opens when you connect.

![The cloud effect on a 99-LED strip](docs/mode-cloud.png)

*The `cloud` effect on 99 LEDs, made with the [emulator](#emulator). See all effects in [Effects](#effects).*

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
pio run -t upload                     # build and flash
```

Connect your phone to the `LED-Config` Wi-Fi network. The settings page opens.

## Hardware

| Item | Notes |
|------|-------|
| Board | ESP8285 module (ESP-01M, ESP-M3) or any ESP8266 board. For another board, change `board` in `platformio.ini`. |
| LEDs | WS2812 or WS2812B strip. The default is **99 LEDs** (`LED_COUNT` in `src/main.cpp`, maximum 255). |
| Data pin | **GPIO3 (RX0)**. The NeoPixelBus DMA method always uses this pin. |
| Power | 5 V. One LED uses up to 60 mA at full white. The effects use much less. |

Wiring:

```
5V supply (+) ──┬──────────────────── LED strip 5V
                └── 3.3V regulator ── ESP VCC
5V supply (−) ──┬──────────────────── LED strip GND
                └──────────────────── ESP GND
ESP GPIO3 (RX) ──── 330 Ω ─────────── LED strip DIN
```

Important:

- Connect the ESP ground to the strip ground.
- Put a 500–1000 µF capacitor across the strip power input.
- A 3.3 V data signal usually works. For long data wires, add a level shifter (for example 74AHCT125).
- GPIO3 is also the serial RX pin. You cannot use `Serial` when the strip operates.
  If flashing fails, disconnect the strip data wire during the upload.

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

2. Build and flash:

   ```bash
   pio run                  # build only
   pio run -t upload        # build and flash over USB serial
   pio device monitor       # serial monitor, 74880 baud (boot messages only)
   ```

The firmware file is `.pio/build/esp8266/firmware.bin`.

## Use the controller

1. Supply power to the board. It starts a Wi-Fi network with the name and password from `secrets.ini`
   (default name: `LED-Config`).
2. Connect your phone or computer to this network. The settings page opens automatically.
   If it does not open, go to <http://192.168.4.1/>.
3. Change the settings. Each change applies immediately.

| Setting | Range | Default | What it does |
|---------|-------|---------|--------------|
| Speed | 0.01–50 rows/s | 5 rows/s | How fast the pattern moves along the strip. The slider is logarithmic, so you can set very slow speeds. The strip always shows 50 frames per second, so slow movement is smooth. |
| Color change time | 1–1800 s | 6 s | Time for the main color to move to the next random color. |
| Mode time | 1–3600 s | 10 s | Time that each enabled effect stays on. Then the next enabled effect starts. |
| Modes | one checkbox for each mode | mode 1 | The effects in the cycle. One effect always stays enabled. |

The settings are in RAM only. They go back to the defaults when the power goes off.

### HTTP API

| Request | Result |
|---------|--------|
| `GET /` | The settings page. |
| `GET /state` | The settings as JSON, for example `{"speed":500,"colorPeriodSec":6,"modePeriodSec":10,"modesMask":1,"modes":["cloud","bicolor","saturation"]}`. `speed` is in 1/100 rows per second (500 = 5 rows/s). `modes` is the list of mode names. |
| `GET /set?sp=&cp=&mp=&mask=` | Changes the settings that you send: `sp` speed (1–5000, in 1/100 rows per second), `cp` color change time, `mp` mode time, `mask` modes. Values outside the range change to the nearest limit. |

`mask` is a bit field: 1 = mode 1, 2 = mode 2, 4 = mode 3. For example, `mask=5` enables modes 1 and 3.

## Effects

All effects use one main color. This color moves slowly to a new random color (see *Color change time*).

**1. `cloud`**: Bright, fully saturated colors near the main color (about ±47°). They move along the strip.

![The cloud effect](docs/mode-cloud.png)

**2. `bicolor`**: The main color and its opposite color. Dark gaps separate them.

![The bicolor effect](docs/mode-bicolor.png)

**3. `saturation`**: The main color only. Some areas are pale or almost white.

![The saturation effect](docs/mode-saturation.png)

The previews use speed 10 rows/s and color change time 4 s, so that the changes are easy to see.
To make them again, run this command in `tools/emulator` for each mode:
`python3 -m ledemu --modes cloud --speed 10 --color-period 4 export --seconds 8 --out ../../docs/mode-cloud.png`.

## Emulator

The emulator shows the effects on your computer. It compiles the firmware code in `lib/effects`
and calls it from Python. Thus the colors are the same as on the strip.

You need Python 3.10 or later with tkinter, and `g++`. You do not need `pip install`.

```bash
cd tools/emulator
python3 -m ledemu                                       # open the live window
python3 -m ledemu --modes cloud,bicolor --mode-period 5 # start with other settings
python3 -m ledemu --web                                 # also serve the device settings page
python3 -m ledemu export --seconds 10 --out effect.png  # save an animation (animated PNG)
python3 -m ledemu --help                                # all options
```

The window shows the strip as it looks in real life. The controls are the same as on the settings page, plus:

- **Time scale**: runs the simulation faster, so you can see slow color changes.
- **Mode**: selects the firmware effects or a Python prototype effect.
- **Prototype settings**: when you select a prototype, sliders for its settings show below the controls.
- **Space**: pauses and continues.

With `--web`, the emulator also serves the settings page of the device on <http://127.0.0.1:8000/>
(use `--web 9000` for another port). It is the same page (`src/web_page.h`) with the same HTTP API and limits.
When you change a setting on the page, the strip and the controls in the window change too.

### Prototype effects

These effects are in Python only (`tools/emulator/ledemu/prototypes/`). Try them, and port the best ones to C++.

| Name | What you see |
|------|--------------|
| `fireworks` | A rocket with a white head and a yellow–red tail flies up, slows down and explodes. The sparks fly apart, flash white, change to a color, crackle and go out. |
| `fireplace` | Two flames grow from the middle of the strip to the ends, with glowing embers at the base. |
| `raindrops` | Drops fall on dark water. Each drop makes two rings that move out and fade. |
| `fireflies` | Yellow-green fireflies blink at random. Each blink pushes the clocks of near fireflies, so after about a minute they blink together. Then they move and start again. |
| `thunderstorm` | Dark clouds. Sometimes lightning flickers through them: 2–5 fast flashes with ragged edges, and the clouds light up. |
| `meteor shower` | Bright meteors fly over the strip. Their tails break up into sparkles. |
| `lava lamp` | Soft blobs of wax move slowly, join together and split again. |
| `pendulum wave` | Each LED is a pendulum with a slightly different length. They make waves, groups and chaos, and after 90 s they are all in step again. |
| `ocean shore` | Waves roll to the beach at the end of the strip, break into white foam, and the foam flows back. |
| `cell division` | A reaction–diffusion model: a cell grows and divides again and again until the strip is full. Then all cells but one die, and it starts again. |

## Add a new effect

All effects are in one file: `lib/effects/src/modes.cpp`. To add an effect, you change only this file.

1. **Make a prototype in Python (optional).** Add a file to `tools/emulator/ledemu/prototypes/`
   and import it in `prototypes/__init__.py`. For an effect that uses only the noise, the main color and the time,
   write a function:

   ```python
   from ..modes import Frame, hsv, prototype

   @prototype("my effect")
   def my_effect(f: Frame) -> list:
       return [hsv(f.hue + f.coarse[i] // 16, 255, 200) for i in range(f.led_count)]
   ```

   For an effect with a state (particles, physics), write a subclass of `Effect` with `start()` and `draw()`.
   Put the settings to tune in `PARAMS`. See `prototypes/fireworks.py` for an example.

   Run `python3 -m ledemu` and select "my effect" in the **Mode** list.
   Change the code and run it again until you like the result.

2. **Write it in C++.** In `lib/effects/src/modes.cpp`, write a render function and add it to `MODES`:

   ```cpp
   void renderMyEffect(const Frame &f, Rgb *out)
   {
       for (uint8_t i = 0; i < f.ledCount; i++)
           out[i] = hsvToRgb(wrapHue(f.hue + f.coarse[i] / 16), 255, 200);
   }

   const Mode MODES[] = {
       ...
       {"my effect", renderMyEffect},
   };
   ```

   The web page, the emulator and the settings get the new mode from `MODES`. You do not change other files.
   The maximum is 8 modes.

3. **Test it.** Run the tests (see [Tests](#tests)). They check every mode in `MODES`.
   To keep the exact output of the new effect, you can add a checksum to `test_render_regression`
   in `test/test_animation/test_main.cpp`.

The Python `Frame` and the C++ `Frame` have the same fields:

| Field | Meaning |
|-------|---------|
| `coarse`, `fine` | Noise values for each LED, 0–4095. `coarse` has large shapes, `fine` has small details. |
| `hue` | Main color, 0–1535 (one full turn of the color wheel). It moves slowly to new colors. |
| `led_count` / `ledCount` | Number of LEDs. |
| `time_ms` / `timeMs` | Time in milliseconds, for effects that change with time (for example, pulses). |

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
- **`Animation`** (`animation.*`) moves the noise by *speed × elapsed time*. Then the current mode
  (`modes.cpp`) changes the noise into colors. `Animation` also moves the main color and switches the modes. The main color moves the shorter way
  around the color wheel, with a smooth start and a smooth stop.
- **`hsvToRgb()`** (`color.*`) changes hue, saturation and brightness into RGB. It uses integers only.
  The hue scale is 0–1535: 6 sectors of 256 steps.
- **`WebPortal`** (`src/web_portal.*`) operates the Wi-Fi access point, a DNS server that sends all
  names to the board, and the web server.
- **NeoPixelBus** sends the data with DMA. The CPU does not stop interrupts, so Wi-Fi stays stable.

The code in `lib/effects` does not use Arduino. Thus the unit tests and the emulator can use the same code as the firmware.

## Project layout

```
platformio.ini          PlatformIO configuration (esp8266 and native test environments)
secrets.ini.example     template for secrets.ini (Wi-Fi name and password, git-ignored)
requirements-dev.txt    Python tools for build, tests and coverage
lib/effects/src/        effect engine, no Arduino dependency
  noise.*                 random source and Perlin noise
  color.*                 HSV to RGB, hue helpers
  settings.*              user settings and their limits
  modes.*                 the effects: one render function for each mode
  animation.*             main color movement, mode switching
src/                    ESP8266 code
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
