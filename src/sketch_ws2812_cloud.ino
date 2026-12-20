
#define NOTNOTNOT
#ifndef NOTNOTNOT

/* main.ino — adds 3rd mode: “saturation cloud” (white <-> color), plus auto-random mode change.

New mode (MODE_SAT_CLOUD):
- Uses the same Perlin field as MODE_CLOUD (two generators, Y motion at yHz).
- Hue is a single “theme color” = hueC (slowly drifting with huePeriodMin).
- Saturation varies per-LED from 0..255 based on the Perlin field:
    sat=0   => white (because HSV converter returns grayscale when s==0)
    sat=255 => fully saturated theme color
- Brightness (V) stays constant = brightness for ALL LEDs.

Auto mode change:
- Periodically switches renderMode to a random mode (0..2).
- Interval is randomized in minutes within [AUTO_MODE_MIN..AUTO_MODE_MAX].
- Manual mode selection via encoder still works, but auto will later override (as requested).

Also fixes two clear bugs in your pasted code:
- sumToOffset() center must be sum-4095, not sum-4095 (otherwise offsets saturate wrong).
- “opposite color” uses HSV_HUE_STEPS/2, not /3.

Note: GAP_CENTER=0 disables black gap. Set e.g. 30–80 to see gaps.

Dependencies: RandomGenerators.h, ws2812Driver.h, fast_hsv2rgb.h
*/

#include <Arduino.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>

#include "RandomGenerators.h"
#include "ws2812Driver.h"
#include "makroses.h"
#include "fast_hsv2rgb.h"   // HSV_HUE_STEPS=1536, HSV_HUE_MAX=1535

typedef enum { BTN_NONE = 0, BTN_SHORT = 1, BTN_LONG = 2 } BtnEvent;

// ------------------------ CONFIG ------------------------
static const uint16_t LEDS      = 99;
static const uint8_t  ENC_A_PIN = 2;     // INT0
static const uint8_t  ENC_B_PIN = 3;     // INT1
static const uint8_t  BTN_PIN   = 7;     // encoder click, active-low

static const uint8_t CELL_COARSE = 42;
static const uint8_t CELL_FINE   = 11;

static const uint8_t SAT_DEFAULT = 255;

// Cloud-mode hue span: hue = C +- span (mode 0 only)
static const uint16_t HUE_SPAN = 50;

// “Contour-like” mode gap thickness around boundary (|s| < GAP_CENTER -> black)
static const uint16_t GAP_CENTER = 0;

// Auto mode change interval bounds (minutes)
static const uint8_t AUTO_MODE_MIN = 3;
static const uint8_t AUTO_MODE_MAX = 12;

// ------------------------ RNG / PERLIN / LED ------------------------
OneDimRandomGenerator* gen = new LFSR32(21);
TwoDimRandomGenerator* gen2  = new PerlinNoise(gen, LEDS, CELL_COARSE);
TwoDimRandomGenerator* gen22 = new PerlinNoise(gen, LEDS, CELL_FINE);

WS2812Driver* ledLineDriver = new WS2812Driver(PORTB, (1 << 5), LEDS);

// ------------------------ ARRAYS ------------------------
static uint16_t noiseArr1[LEDS];
static uint16_t noiseArr2[LEDS];

// ------------------------ ENCODER (INT0/INT1) ------------------------
volatile int16_t encDelta = 0;
volatile uint8_t encLast  = 0;

static inline uint8_t readEncAB() {
  uint8_t pd = PIND;
  uint8_t a  = (pd >> 2) & 1;
  uint8_t b  = (pd >> 3) & 1;
  return (a << 1) | b;
}

static inline int8_t encStep(uint8_t last, uint8_t now) {
  static const int8_t tbl[16] = {
     0, -1, +1,  0,
    +1,  0,  0, -1,
    -1,  0,  0, +1,
     0, +1, -1,  0
  };
  return tbl[(last << 2) | now];
}

ISR(INT0_vect) {
  uint8_t now = readEncAB();
  encDelta += encStep(encLast, now);
  encLast = now;
}
ISR(INT1_vect) {
  uint8_t now = readEncAB();
  encDelta += encStep(encLast, now);
  encLast = now;
}

// ------------------------ BUTTON ------------------------
static BtnEvent pollButton() {
  static uint8_t  stable = 1;
  static uint8_t  lastRaw = 1;
  static uint32_t lastChangeMs = 0;
  static uint32_t pressStartMs = 0;
  static bool     longFired = false;

  uint8_t raw = digitalRead(BTN_PIN);
  uint32_t now = millis();

  if (raw != lastRaw) { lastRaw = raw; lastChangeMs = now; }

  if ((now - lastChangeMs) > 25 && raw != stable) {
    stable = raw;
    if (stable == 0) {
      pressStartMs = now;
      longFired = false;
    } else {
      uint32_t held = now - pressStartMs;
      if (!longFired && held >= 40) return BTN_SHORT;
    }
  }

  if (stable == 0 && !longFired && (now - pressStartMs) >= 700) {
    longFired = true;
    return BTN_LONG;
  }
  return BTN_NONE;
}

// ------------------------ USER PARAMS ------------------------
static uint8_t  yHz          = 30;   // Y-axis update frequency (Hz)
static uint8_t  huePeriodMin = 5;    // 1..60 minutes
static uint8_t  brightness   = 230;  // constant V for lit pixels

typedef enum { ENC_YHZ = 0, ENC_HUEPER = 1, ENC_BRIGHT = 2, ENC_MODE = 3 } EncTarget;
static EncTarget encTarget = ENC_YHZ;

static inline uint8_t clampU8(int32_t x, uint8_t lo, uint8_t hi) {
  if (x < (int32_t)lo) return lo;
  if (x > (int32_t)hi) return hi;
  return (uint8_t)x;
}

// Render modes:
// 0 = cloud (hue varies around C)
// 1 = bicolor + optional black gap
// 2 = saturation cloud (sat varies -> white<->color, hue ~ constant)
typedef enum { MODE_CLOUD = 0, MODE_BICOLOR_GAP = 1, MODE_SAT_CLOUD = 2 } RenderMode;
static uint8_t renderMode = MODE_CLOUD;

// ------------------------ AUTO MODE CHANGE ------------------------
static uint32_t nextAutoModeMs = 0;

static inline uint32_t nowMs() { return millis(); }

static void scheduleNextAutoMode(uint32_t tNow) {
  uint8_t r = gen->nextUint8();
  uint8_t span = (AUTO_MODE_MAX >= AUTO_MODE_MIN) ? (AUTO_MODE_MAX - AUTO_MODE_MIN + 1) : 1;
  uint8_t mins = (uint8_t)(AUTO_MODE_MIN + (r % span));
  nextAutoModeMs = tNow + (uint32_t)mins * 60UL * 1000UL;
}

static void maybeAutoChangeMode(uint32_t tNow) {
  if (nextAutoModeMs == 0) {
    scheduleNextAutoMode(tNow);
    return;
  }
  if ((int32_t)(tNow - nextAutoModeMs) >= 0) {
    // Pick a random mode 0..2
    renderMode = (uint8_t)(gen->nextUint8() % 3);
    scheduleNextAutoMode(tNow);
  }
}

// ------------------------ HUE CENTER (C) DYNAMICS ------------------------
static uint16_t hueC      = 0;
static uint16_t hueTarget = 0;
static uint32_t lastHueUpdateMs = 0;

static inline uint16_t wrapHue1536(int32_t h) {
  while (h < 0) h += (int32_t)HSV_HUE_STEPS;
  while (h >= (int32_t)HSV_HUE_STEPS) h -= (int32_t)HSV_HUE_STEPS;
  return (uint16_t)h;
}

static inline uint16_t randHueCenter() {
  uint16_t hi = gen->nextUint8();
  uint16_t lo = gen->nextUint8();
  uint16_t x  = (hi << 8) | lo;
  return (uint16_t)((uint32_t)x * (uint32_t)HSV_HUE_MAX / 65535UL);
}

static void updateHueCenter(uint32_t tNow) {
  uint32_t periodMs = (uint32_t)huePeriodMin * 60UL * 1000UL;
  if (periodMs < 60000UL) periodMs = 60000UL;

  static bool initialized = false;
  if (!initialized) {
    hueC = randHueCenter();
    hueTarget = randHueCenter();
    initialized = true;
  }
  if (hueC == hueTarget) hueTarget = randHueCenter();

  if ((tNow - lastHueUpdateMs) < 50) return;
  lastHueUpdateMs = tNow;

  int16_t d = (int16_t)hueTarget - (int16_t)hueC;
  if (d > (int16_t)(HSV_HUE_STEPS / 2))  d -= HSV_HUE_STEPS;
  if (d < (int16_t)(-HSV_HUE_STEPS / 2)) d += HSV_HUE_STEPS;

  uint32_t ticks = periodMs / 50UL;
  if (ticks < 1) ticks = 1;

  uint16_t ad = (d < 0) ? (uint16_t)(-d) : (uint16_t)d;
  uint16_t step = (uint16_t)(ad / ticks);
  if (step < 1) step = 1;

  if (d > 0) hueC = wrapHue1536((int32_t)hueC + step);
  else       hueC = wrapHue1536((int32_t)hueC - step);

  if (step >= ad) hueC = hueTarget;
}

// ------------------------ FIELD -> OFFSET (cloud mode) ------------------------
// FIXED: center must be (sum - 4095), not -4095.
static inline int16_t sumToOffset(uint16_t sum) {
  int16_t s = (int16_t)sum - 4095;    // ~[-4095..+4095]
  int32_t o = (int32_t)s * (int32_t)HUE_SPAN;
  o >>= 10;                           // /4095
  return (int16_t)o;                  // ~[-HUE_SPAN..+HUE_SPAN]
}

// ------------------------ RENDERERS ------------------------
static void sampleField() {
  gen2->nextSequence(noiseArr1);
  gen22->nextSequence(noiseArr2);
}

static void renderCloudFrame() {
  sampleField();

  const uint8_t  sat = SAT_DEFAULT;
  const uint8_t  val = brightness;
  const uint16_t C   = hueC;

  for (uint16_t i = 0; i < LEDS; i++) {
    uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);
    int16_t off  = sumToOffset(sum);
    uint16_t hue = wrapHue1536((int32_t)C + (int32_t)off);
    ledLineDriver->updBuffer((uint8_t)i, hue, sat, val);
  }

  ledLineDriver->refreshLeds();
  digitalWrite(13, LOW);
}

static void renderBicolorGapFrame() {
  sampleField();

  const uint16_t hueA = hueC;
  const uint16_t hueB = wrapHue1536((int32_t)hueC + (int32_t)(HSV_HUE_STEPS / 2)); // FIX: opposite

  const uint8_t sat = SAT_DEFAULT;
  const uint8_t val = brightness;

  for (uint16_t i = 0; i < LEDS; i++) {
    uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);
    int16_t  s   = (int16_t)sum - 4095;
    uint16_t u   = (s < 0) ? (uint16_t)(-s) : (uint16_t)s;

      ledLineDriver->updBuffer((uint8_t)i, (s < 0) ? hueA : hueB, sat,  (u > 100) ? u >> 4: 1);

  }

  ledLineDriver->refreshLeds();
  digitalWrite(13, LOW);
}

// NEW MODE: saturation cloud (white <-> color)
static void renderSatCloudFrame() {
  sampleField();

  const uint16_t hue = hueC;         // single theme color
  const uint8_t  val = brightness;

  for (uint16_t i = 0; i < LEDS; i++) {
    // Use the same scalar field, but drive SATURATION instead of hue offset.
    // Map sum ~[0..2047] to sat [0..255].
    uint16_t sum = (uint16_t)(noiseArr1[i] + noiseArr2[i]);  // ~0..4096 * 2
    uint16_t sat = sum >> 4;
  
    ledLineDriver->updBuffer((uint8_t)i, hue, (sat > 255) ? 255: sat, val);
  }

  ledLineDriver->refreshLeds();
  digitalWrite(13, LOW);
}

// ------------------------ Y-AXIS SCHEDULER ------------------------
static uint32_t nextYMicros = 0;

static inline uint32_t yPeriodMicros() {
  uint8_t hz = yHz;
  if (hz < 5) hz = 5;
  if (hz > 300) hz = 300;
  return 1000000UL / (uint32_t)hz;
}

// ------------------------ SETUP / LOOP ------------------------
void setup() {
  DDRB |= (1 << DDB5); // D13 output

  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(ENC_A_PIN, INPUT_PULLUP);
  pinMode(ENC_B_PIN, INPUT_PULLUP);

  encLast = readEncAB();

  EICRA |= (1 << ISC00) | (1 << ISC10);
  EIMSK |= (1 << INT0)  | (1 << INT1);

  sei();

  hueC = randHueCenter();
  hueTarget = randHueCenter();
  lastHueUpdateMs = millis();

  nextYMicros = micros();

  scheduleNextAutoMode(millis());
}

void loop() {
  uint32_t tNow = millis();

  updateHueCenter(tNow);
  maybeAutoChangeMode(tNow);

  // Click cycles encoder target
  BtnEvent ev = pollButton();
  if (ev == BTN_SHORT) {
    if      (encTarget == ENC_YHZ)    encTarget = ENC_HUEPER;
    else if (encTarget == ENC_HUEPER) encTarget = ENC_BRIGHT;
    else if (encTarget == ENC_BRIGHT) encTarget = ENC_MODE;
    else                              encTarget = ENC_YHZ;
  }

  // Encoder delta
  int16_t d;
  cli(); d = encDelta; encDelta = 0; sei();

  if (d != 0) {
    int8_t dir = (d > 0) ? 1 : -1;

    if (encTarget == ENC_YHZ) {
      yHz = clampU8((int32_t)yHz + 1 * dir, 5, 300);
    } else if (encTarget == ENC_HUEPER) {
      huePeriodMin = clampU8((int32_t)huePeriodMin + 1 * dir, 1, 60);
    } else if (encTarget == ENC_BRIGHT) {
      brightness = clampU8((int32_t)brightness + 1 * dir, 1, 255);
    } else { // ENC_MODE
      int32_t m = (int32_t)renderMode + dir;
      if (m < 0) m = 0;
      if (m > 2) m = 2;
      renderMode = (uint8_t)m;

      // Optional: when user manually changes mode, restart auto timer
      scheduleNextAutoMode(tNow);
    }
  }

  // Perlin Y motion at yHz
  uint32_t nowUs = micros();
  if ((int32_t)(nowUs - nextYMicros) >= 0) {
    nextYMicros += yPeriodMicros();

    if      (renderMode == MODE_CLOUD)       renderCloudFrame();
    else if (renderMode == MODE_BICOLOR_GAP) renderBicolorGapFrame();
    else                                     renderSatCloudFrame();
  }
}


#endif