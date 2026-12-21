#pragma once
#include <Arduino.h>

// Settings page. It reads /state and sends changes to /set.
static const char WEB_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>LED Config</title>
  <style>
    body { font-family: sans-serif; margin: 16px; }
    .row { margin: 14px 0; }
    .label { display: block; margin-bottom: 6px; }
    input[type=range] { width: 100%; }
    .modes { display: grid; grid-template-columns: 1fr; gap: 8px; }
    .box { padding: 10px; border: 1px solid #ccc; border-radius: 10px; }
    .small { color:#555; font-size: 13px; }
  </style>
</head>
<body>
  <h2>LED Strip Settings</h2>
  <div class="small">
    Changes apply immediately. Settings reset when the power goes off.
  </div>

  <div class="row box">
    <span class="label">Speed (rows per second): <b id="spVal">0</b></span>
    <input id="sp" type="range" min="0" max="1000" value="730">
    <div class="small">Left = very slow and smooth, right = fast</div>
  </div>

  <div class="row box">
    <span class="label">Color change time (seconds): <b id="cpVal">0</b>s</span>
    <input id="cp" type="range" min="1" max="1800" value="6">
    <div class="small">Time to move to the next random color</div>
  </div>

  <div class="row box">
    <span class="label">Mode time (seconds per mode): <b id="mpVal">0</b>s</span>
    <input id="mp" type="range" min="1" max="3600" value="10">
    <div class="small">Time before the next enabled mode starts</div>
  </div>

  <div class="row box">
    <div class="label">Modes</div>
    <div id="modes" class="modes"></div>
    <div class="small">One mode always stays enabled.</div>
  </div>

<script>
// The speed slider is logarithmic: 0..1000 -> speed 1..5000 (0.01..50 rows/s).
const SPEED_MAX = 5000;
const sliderToSpeed = pos => Math.round(Math.pow(SPEED_MAX, pos / 1000));
const speedToSlider = speed => Math.round(1000 * Math.log(speed) / Math.log(SPEED_MAX));
let speed = 500; // exact value; the slider position is rounded
const showSpeed = () => spVal.textContent = (speed / 100).toFixed(2);

function modeBoxes() {
  return [...modes.querySelectorAll('input')];
}

async function getState() {
  const r = await fetch('/state', { cache: 'no-store' });
  const s = await r.json();
  speed = s.speed;
  sp.value = speedToSlider(speed);
  cp.value = s.colorPeriodSec;
  mp.value = s.modePeriodSec;
  // One checkbox per mode name from the firmware.
  modes.innerHTML = s.modes.map((name, i) =>
    `<label><input type="checkbox" ${(s.modesMask >> i) & 1 ? 'checked' : ''}> ${i + 1}: ${name}</label>`
  ).join('');
  modeBoxes().forEach(box => box.onchange = scheduleSend);
  showSpeed();
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

let t = null;
function scheduleSend() {
  if (t) clearTimeout(t);
  t = setTimeout(sendState, 120);
}

async function sendState() {
  const mask = modeBoxes().reduce((m, box, i) => box.checked ? m | (1 << i) : m, 0);
  const url = `/set?sp=${speed}&cp=${cp.value}&mp=${mp.value}&mask=${mask}`;
  await fetch(url, { method: 'GET', cache: 'no-store' });
  showSpeed();
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

sp.oninput = () => { speed = sliderToSpeed(sp.value); showSpeed(); scheduleSend(); };
cp.oninput = scheduleSend;
mp.oninput = scheduleSend;

getState();
</script>
</body>
</html>
)HTML";
