#pragma once
#include <Arduino.h>

// Settings page. It reads /state and sends changes to /set.
// The mode list and the mode settings come from /state, so a new mode
// needs no change here.
static const char WEB_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>LED Config</title>
  <style>
    body { font-family: sans-serif; margin: 16px; max-width: 640px; }
    .box { margin: 12px 0; padding: 10px; border: 1px solid #ccc; border-radius: 10px; }
    .label { display: block; margin-bottom: 6px; }
    input[type=range] { width: 100%; }
    .small { color: #555; font-size: 13px; }
    .mode { border: 1px solid #ddd; border-radius: 8px; margin: 6px 0; }
    .mode.now { border-color: #2a7; background: #f2fbf6; }
    .mode summary { display: flex; align-items: center; gap: 8px; padding: 8px; cursor: pointer; }
    .mode summary .name { flex: 1; }
    .mode .badge { display: none; font-size: 12px; color: #fff; background: #2a7; border-radius: 6px; padding: 1px 6px; }
    .mode.now .badge { display: inline; }
    .mode .params { padding: 0 10px 8px 34px; }
    .mode .params .small { margin: 6px 0 2px; }
    button { padding: 4px 10px; }
  </style>
</head>
<body>
  <h2>LED Strip Settings</h2>
  <div class="small">Changes apply immediately. Settings reset when the power goes off.</div>

  <div class="box">
    <span class="label">Speed (rows per second): <b id="spVal"></b></span>
    <input id="sp" type="range" min="0" max="1000" value="730">
    <div class="small">Movement of the noise modes. Left = very slow and smooth, right = fast.</div>
  </div>

  <div class="box">
    <span class="label">Color change time: <b id="cpVal"></b> s</span>
    <input id="cp" type="range" min="1" max="1800" value="6">
    <div class="small">Time to move to the next random main color</div>
  </div>

  <div class="box">
    <span class="label">Mode time: <b id="mpVal"></b> s</span>
    <input id="mp" type="range" min="1" max="3600" value="10">
    <div class="small">Time before the next checked mode starts</div>
  </div>

  <div class="box">
    <div class="label">Modes
      <button id="allButton" type="button">All</button>
      <button id="onlyButton" type="button">Only now</button>
    </div>
    <div class="small">Checked modes play in turn. "Show" starts a mode now.
      Open a mode to change its settings. One mode always stays checked.</div>
    <div id="modes"></div>
  </div>

<script>
// The speed slider is logarithmic: 0..1000 -> speed 1..5000 (0.01..50 rows/s).
const SPEED_MAX = 5000;
const sliderToSpeed = pos => Math.round(Math.pow(SPEED_MAX, pos / 1000));
const speedToSlider = speed => Math.round(1000 * Math.log(speed) / Math.log(SPEED_MAX));
const show = (v, decimals) => (v / Math.pow(10, decimals)).toFixed(decimals);

let speed = 500; // exact value; the slider position is rounded
let current = 0; // the mode on the strip now
const boxes = []; // the mode checkboxes

// Collect changes and send them together, at most every 150 ms.
const pending = {};
let timer = null;
function send(values) {
  Object.assign(pending, values);
  clearTimeout(timer);
  timer = setTimeout(() => {
    const query = new URLSearchParams(pending).toString();
    for (const key in pending) delete pending[key];
    fetch('/set?' + query, { cache: 'no-store' });
  }, 150);
}

function showValues() {
  spVal.textContent = show(speed, 2);
  cpVal.textContent = cp.value;
  mpVal.textContent = mp.value;
}

const mask = () => boxes.reduce((m, box, i) => box.checked ? m | (1 << i) : m, 0);

function setNow(mode) {
  current = mode;
  document.querySelectorAll('.mode').forEach((card, i) => card.classList.toggle('now', i === mode));
}

function makeMode(mode, i, checked) {
  const card = document.createElement('details');
  card.className = 'mode';
  const head = document.createElement('summary');
  const box = document.createElement('input');
  box.type = 'checkbox';
  box.checked = checked;
  box.onchange = () => send({ mask: mask() });
  boxes.push(box);
  const name = document.createElement('span');
  name.className = 'name';
  name.textContent = (i + 1) + '. ' + mode.name + (mode.params.length ? ' \u25BE' : '');
  const badge = document.createElement('span');
  badge.className = 'badge';
  badge.textContent = 'now';
  const button = document.createElement('button');
  button.type = 'button';
  button.textContent = 'Show';
  button.onclick = e => {
    e.preventDefault(); // do not open or close the card
    box.checked = true;
    fetch('/set?show=' + i, { cache: 'no-store' });
    setNow(i);
  };
  head.append(box, name, badge, button);
  card.append(head);

  const params = document.createElement('div');
  params.className = 'params';
  mode.params.forEach((p, k) => {
    const label = document.createElement('div');
    label.className = 'small';
    const slider = document.createElement('input');
    slider.type = 'range';
    slider.min = p.min;
    slider.max = p.max;
    slider.value = p.value;
    const update = () => label.textContent = p.name + ': ' + show(slider.value, p.decimals);
    slider.oninput = () => { update(); send({ mode: i, ['p' + k]: slider.value }); };
    update();
    params.append(label, slider);
  });
  if (!mode.params.length) params.textContent = 'This mode has no settings.';
  card.append(params);
  return card;
}

async function getState() {
  const r = await fetch('/state', { cache: 'no-store' });
  return r.json();
}

async function load() {
  const s = await getState();
  speed = s.speed;
  sp.value = speedToSlider(speed);
  cp.value = s.colorPeriodSec;
  mp.value = s.modePeriodSec;
  showValues();
  s.modes.forEach((mode, i) => modes.append(makeMode(mode, i, (s.modesMask >> i) & 1)));
  setNow(s.mode);
  setInterval(refresh, 2000);
}

// Follow the strip: the mode on it now, and the checked modes.
async function refresh() {
  if (Object.keys(pending).length) return; // a change is on its way
  const s = await getState();
  boxes.forEach((box, i) => box.checked = ((s.modesMask >> i) & 1) === 1);
  setNow(s.mode);
}

sp.oninput = () => { speed = sliderToSpeed(sp.value); showValues(); send({ sp: speed }); };
cp.oninput = () => { showValues(); send({ cp: cp.value }); };
mp.oninput = () => { showValues(); send({ mp: mp.value }); };
allButton.onclick = () => { boxes.forEach(box => box.checked = true); send({ mask: mask() }); };
onlyButton.onclick = () => { boxes.forEach((box, i) => box.checked = i === current); send({ mask: mask() }); };

load();
</script>
</body>
</html>
)HTML";
