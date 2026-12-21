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
    <span class="label">Speed (frames per second): <b id="spVal">0</b></span>
    <input id="sp" type="range" min="5" max="255" value="5">
    <div class="small">Larger = faster movement</div>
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
    <div class="modes">
      <label><input id="m1" type="checkbox"> Mode 1: color clouds</label>
      <label><input id="m2" type="checkbox"> Mode 2: two colors with dark gaps</label>
      <label><input id="m3" type="checkbox"> Mode 3: saturation clouds</label>
    </div>
    <div class="small">One mode always stays enabled.</div>
  </div>

<script>
async function getState() {
  const r = await fetch('/state', { cache: 'no-store' });
  const s = await r.json();
  sp.value = s.smoothness;
  cp.value = s.colorPeriodSec;
  mp.value = s.modePeriodSec;
  m1.checked = (s.modesMask & 1) !== 0;
  m2.checked = (s.modesMask & 2) !== 0;
  m3.checked = (s.modesMask & 4) !== 0;
  spVal.textContent = sp.value;
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

let t = null;
function scheduleSend() {
  if (t) clearTimeout(t);
  t = setTimeout(sendState, 120);
}

async function sendState() {
  const mask = (m1.checked?1:0) | (m2.checked?2:0) | (m3.checked?4:0);
  const url = `/set?sp=${sp.value}&cp=${cp.value}&mp=${mp.value}&mask=${mask}`;
  await fetch(url, { method: 'GET', cache: 'no-store' });
  spVal.textContent = sp.value;
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

sp.oninput = scheduleSend;
cp.oninput = scheduleSend;
mp.oninput = scheduleSend;
m1.onchange = scheduleSend;
m2.onchange = scheduleSend;
m3.onchange = scheduleSend;

getState();
</script>
</body>
</html>
)HTML";
