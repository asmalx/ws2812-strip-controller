# WS2812 Strip Controller

Firmware for an **ESP8266 / ESP8285** board that drives an addressable **WS2812(B)** LED strip
with slowly drifting, Perlin-noise based colour effects. Settings are changed from a phone:
the board starts its own Wi-Fi access point with a captive portal, so connecting to it opens
the settings page automatically.

> The folder this project came from was called `esp_32_ws1228_v1`, but the target is an
> **ESP8266-family** chip (`board = esp8285` in `platformio.ini`), not an ESP32.

![The three effects over 18 seconds, made with the emulator](docs/effects.png)

*The three effects, 6 seconds each: colour clouds, two colours with dark gaps, saturation clouds.
Each row is one frame of the 99-LED strip; time goes down. Made with `tools/emulator`.*

## Features

- 3 animated effects, auto-cycled on a configurable period:
  | # | Name in UI | Code name | What it looks like |
  |---|------------|-----------|--------------------|
  | 1 | Color clouds | `MODE_CLOUD` | Fully saturated colours wandering around a slowly drifting "theme" hue |
  | 2 | Color dichotomy | `MODE_BICOLOR_GAP` | Two complementary colours (theme hue and its opposite), separated by dark gaps |
  | 3 | Hue clouds | `MODE_SAT_CLOUD` | One theme hue; clouds of varying saturation (from pastel/white to deep colour) |
- Theme hue drifts smoothly to a new random colour every *colour period*.
- Captive-portal web UI (works on Android, iOS/macOS and Windows probes).
- Integer-only maths: no floating point in the render loop.
- DMA output through NeoPixelBus: no interrupts disabled while sending data, so Wi-Fi stays stable.

## Hardware

| Item | Notes |
|------|-------|
| MCU | ESP8285 module (ESP-01M, ESP-M3, …) or any ESP8266 board (change `board` in `platformio.ini`) |
| LEDs | WS2812 / WS2812B strip, **99 LEDs** by default (`LEDS` in `src/main.cpp`) |
| Data pin | **GPIO3 (RX0)**, fixed by the NeoPixelBus ESP8266 DMA (I2S) method |
| Power | 5 V supply sized for the strip (≈60 mA per LED at full white; the effects use far less) |

Wiring:

```
5V PSU (+) ──┬──────────────── LED strip 5V
             └── 3.3V regulator ── ESP VCC
5V PSU (−) ──┬──────────────── LED strip GND
             └──────────────── ESP GND
ESP GPIO3 (RX) ── ~330 Ω ───── LED strip DIN
```

Tips:

- Common ground between the ESP and the strip is mandatory.
- A 3.3 V data line usually works with WS2812B; for long wires add a level shifter (e.g. 74AHCT125).
- Because GPIO3 is the UART RX pin, **`Serial` cannot be used** while the strip runs, and you may
  need to disconnect the strip's data line while flashing over UART.
- Put a 500–1000 µF capacitor across the strip's power input.

## Building and flashing

Requires [PlatformIO](https://platformio.org/) (CLI or the VS Code extension).
To install the same tool versions as CI: `pip install -r requirements-dev.txt`.

```bash
pio run                     # build
pio run -t upload           # flash over USB-serial
pio device monitor          # serial monitor (74880 baud shows ROM boot messages)
```

The prebuilt binary ends up in `.pio/build/esp8266/firmware.bin`.

## Emulator

`tools/emulator` shows the effects on your computer. It compiles the firmware's own
`lib/effects` code and calls it from Python, so the colours are the same as on the strip.

Requirements: Python 3.10 or later with tkinter, and `g++`. No `pip install` is necessary.

```bash
cd tools/emulator
python3 -m ledemu                                     # live window
python3 -m ledemu --modes cloud,bicolor --mode-period 5
python3 -m ledemu export --seconds 30 --out effect.png  # history as an image
python3 -m unittest -v                                # emulator tests
```

The window shows the strip at the bottom and its history above it: one row per frame,
the newest at the bottom. Use the sliders as on the web page. "Time scale" runs the
simulation faster, so you can see slow colour changes. Press Space to pause.

### Add a new mode

1. Make a prototype in Python. Add a function to `tools/emulator/ledemu/modes.py`:

   ```python
   @prototype("my mode")
   def my_mode(f: Frame) -> list[tuple[int, int, int]]:
       return [hsv_to_rgb(f.hue + f.coarse[i] // 16, 255, 200) for i in range(f.led_count)]
   ```

   `f.coarse` and `f.fine` are the firmware noise rows (0–4095 per LED). `f.hue` is the theme
   hue (0–1535). Select "my mode" in the "Mode" list of the window, or use `--prototype "my mode"`.
2. When you like it, port it to C++: add a value to `Mode` in `lib/effects/src/animation.h`,
   add a render function in `animation.cpp` and a `case` in `Animation::render()`.
3. Add a checkbox in `src/web_page.h` and the name to `MODE_NAMES` in
   `tools/emulator/ledemu/engine.py`. Set `Settings::ALL_MODES` to the new bit mask.
4. Add a checksum for the new mode to the regression tests.

## Tests

The effect engine in `lib/effects` has unit tests. They run on your computer, not on the board.

```bash
pio test -e native          # run the unit tests (Unity)
scripts/coverage.sh         # run the tests and make coverage/index.html (needs gcovr)
```

The coverage script fails if line coverage of `lib/` goes below 90 %.
Regression tests lock the exact output of each effect. If you change an effect on purpose,
update the expected checksums in `test/test_animation/test_main.cpp`.

## CI/CD

GitHub Actions runs on every pull request and on every push to `main`:

| Job | What it does |
|-----|--------------|
| Unit tests and coverage | Runs `scripts/coverage.sh`. Puts the coverage summary on the run page and uploads the HTML report. |
| Build firmware | Runs `pio run -e esp8266` and uploads `firmware.bin`. |

To make a release, push a version tag:

```bash
git tag v1.0.0
git push origin v1.0.0
```

The release workflow runs CI, builds the firmware and publishes a GitHub release with the `.bin` file.
The release binary uses the placeholder Wi-Fi password. For real use, build it yourself with your `secrets.ini`.

Dependabot checks the GitHub Actions and the Python tools (`requirements-dev.txt`) every month.

## Usage

1. Power the board. It starts a Wi-Fi access point:
   - SSID: `LED-Config`
   - Password: the value of `AP_PASS` in your `secrets.ini`.
   Before the first build, run `cp secrets.ini.example secrets.ini` and set your own password.
   `secrets.ini` is git-ignored and `pio run` reads it automatically.
   Without it, the build shows a warning and uses the placeholder password `change-me-please`.
2. Connect from a phone or laptop. The settings page should pop up automatically; if it does not,
   open <http://192.168.4.1/>.
3. Adjust:

| Control | Range | Meaning |
|---------|-------|---------|
| Speed | 5–255 | Frame rate in Hz. Each frame moves the noise one row, so a higher value gives faster movement |
| Color change time | 1–1800 s | Time for the theme hue to move to a new random colour |
| Mode time | 1–3600 s | How long each enabled mode stays on before switching to the next one |
| Modes | checkboxes | Which effects take part in the cycle. At least one is always kept enabled |

Settings live in RAM only and reset to defaults on power-cycle.

### HTTP API

| Endpoint | Description |
|----------|-------------|
| `GET /` | Settings page |
| `GET /state` | Current settings as JSON: `{"smoothness":5,"colorPeriodSec":6,"modePeriodSec":10,"modesMask":1}` |
| `GET /set?sp=&cp=&mp=&mask=` | Update any subset of settings; values are clamped to the ranges above |

`mask` is a bit field: bit 0 is mode 1, bit 1 is mode 2, bit 2 is mode 3.

## How it works

```
             ┌─────────────┐   12-bit rows   ┌──────────────┐      RGB      ┌──────────────┐
 Lfsr32 ───▶ │ PerlinNoise │ ──────────────▶ │  renderer    │ ─────────────▶│ NeoPixelBus  │──▶ strip
 (random)    │ coarse+fine │                 │ (per mode)   │  HSV → RGB    │  (DMA, GPIO3)│
             └─────────────┘                 └──────────────┘               └──────────────┘
                                                    ▲
                   WebPortal (captive portal) ──────┘ settings
```

- **`Lfsr32`** (`noise.*`) is a 32-bit linear-feedback shift register that produces
  random bytes.
- **`PerlinNoise`** builds a 2-D gradient-noise field one row at a time. The X axis is the LED
  index and the Y axis is time: every frame `nextRow()` returns the next row, so the pattern
  slides smoothly. Gradients take one of 4 directions; the result is a 12-bit value (0–4095).
  Two fields are summed: a coarse one (cell size 42 LEDs) and a fine one (cell size 11 LEDs).
- **Renderers** in `animation.cpp` turn the summed field (≈0–8190, centred at ≈4095) into colours:
  - *Cloud*: hue = theme hue + offset proportional to the field.
  - *Bicolour gap*: the sign of the field picks the theme hue or its complement; the distance from
    the centre sets brightness, so zero crossings become dark gaps.
  - *Saturation cloud*: the field sets saturation, hue is constant.
- **Theme hue** moves along the shorter way round the colour wheel towards a random target,
  then picks a new target.
- **`hsvToRgb()`** (`color.*`) converts HSV to RGB with integer maths. Hue is on a 0–1535 scale: 6 sectors
  of 256 steps.
- **`WebPortal`** runs a soft-AP, a wildcard DNS server and the web server.

## Project layout

```
platformio.ini          PlatformIO configuration
secrets.ini.example     template for the git-ignored secrets.ini (Wi-Fi credentials)
lib/effects/src/        portable effect engine, no Arduino dependency
  noise.*               Lfsr32 random source, row-by-row Perlin noise
  color.*               integer HSV to RGB, hue helpers
  settings.*            user settings with range checks
  animation.*           modes, theme hue drift, mode switching, rendering
src/                    ESP8266-only code
  main.cpp              configuration, setup(), loop(), frame timing
  web_portal.*          Wi-Fi access point, captive portal, HTTP API
  web_page.h            settings page (HTML)
test/                   unit tests for lib/effects (Unity, run on the host)
tools/emulator/         Python emulator (ledemu package, C API, tests)
scripts/coverage.sh     tests + coverage report
.github/                CI/CD workflows, Dependabot, PR template
```
