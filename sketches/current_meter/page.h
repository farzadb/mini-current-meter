// The meter's web page. It loads nothing from the internet, so it also works on the meter's own hotspot.

const char PAGE[] = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Current meter</title>
<link rel="icon" href="data:,">
<style>
:root {
  color-scheme: light dark;
  --plane: #f9f9f9;
  --surface: #ffffff;
  --ink: #191919;
  --ink-2: #666666;
  --grid: #e7e7e7;
  --axis: #c2c2c2;
  --border: rgba(11, 11, 11, 0.10);
  --amps: #257de0;
  --volts: #f47230;
}
@media (prefers-color-scheme: dark) {
  :root {
    --plane: #0b0b0b;
    --surface: #191919;
    --ink: #efefef;
    --ink-2: #9c9c9c;
    --grid: #303030;
    --axis: #474747;
    --border: rgba(255, 255, 255, 0.10);
    --amps: #338ced;
    --volts: #e76624;
  }
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--plane); color: var(--ink); font: 16px/1.45 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 960px; margin: 0 auto; padding: 16px; display: grid; grid-template-columns: minmax(0, 1fr); gap: 16px; }
header { display: flex; flex-wrap: wrap; justify-content: space-between; align-items: baseline; gap: 4px 16px; }
h1 { margin: 0; font-size: 1.125rem; }
header p { margin: 0; color: var(--ink-2); }
.card { margin: 0; padding: 16px; background: var(--surface); border: 1px solid var(--border); border-radius: 12px; }
.old { opacity: 0.45; }

.readings { display: grid; grid-template-columns: repeat(auto-fit, minmax(120px, 1fr)); gap: 12px 16px; }
.readings .main { grid-column: 1 / -1; }
.readings dt { color: var(--ink-2); font-size: 0.875rem; }
.readings dd { margin: 0; font-size: 1.375rem; font-weight: 600; white-space: nowrap; }
.readings .main dd { font-size: 3.25rem; line-height: 1.15; }

.controls { display: flex; flex-wrap: wrap; gap: 12px; align-items: end; min-width: 0; margin: 0; padding: 0; border: 0; }
label { display: grid; grid-template-columns: minmax(0, 1fr); gap: 4px; color: var(--ink-2); font-size: 0.875rem; }
select, input, button { min-height: 40px; max-width: 100%; padding: 0 12px; font: inherit; font-size: 1rem; color: var(--ink); background: var(--surface); border: 1px solid var(--axis); border-radius: 8px; }
button { cursor: pointer; font-weight: 600; }
button:hover, select:hover { border-color: var(--ink-2); }
button:disabled, select:disabled { opacity: 0.45; cursor: default; }
:focus-visible { outline: 2px solid var(--amps); outline-offset: 2px; }

.charts { position: relative; display: grid; grid-template-columns: minmax(0, 1fr); gap: 16px; }
.charts figure { padding: 12px 12px 8px; }
figcaption { display: flex; justify-content: space-between; align-items: baseline; font-weight: 600; font-size: 0.9375rem; }
figcaption small { color: var(--ink-2); font-weight: 400; }
svg { display: block; width: 100%; height: 210px; touch-action: pan-y; user-select: none; -webkit-user-select: none; border-radius: 4px; cursor: crosshair; }
svg:focus:not(:focus-visible) { outline: none; }
svg * { pointer-events: none; }
svg text { fill: var(--ink-2); font-size: 12px; font-variant-numeric: tabular-nums; }
.grid { stroke: var(--grid); }
.axis { stroke: var(--axis); }
.line { fill: none; stroke-width: 2; stroke-linejoin: round; stroke-linecap: round; }
.dot { stroke: var(--surface); stroke-width: 2; }
.picked { fill: var(--ink-2); opacity: 0.2; }
#tip { position: absolute; top: 0; left: 0; pointer-events: none; padding: 8px 12px; font-size: 0.875rem; background: var(--surface); border: 1px solid var(--axis); border-radius: 8px; box-shadow: 0 2px 8px rgba(0, 0, 0, 0.15); }
#tip b { font-size: 1rem; }
#tip div { display: flex; align-items: center; gap: 8px; white-space: nowrap; }
#tip i { width: 12px; height: 2px; }
#tip span, #tip p { margin: 0; color: var(--ink-2); white-space: pre; }
[hidden] { display: none !important; }

table { width: 100%; border-collapse: collapse; font-variant-numeric: tabular-nums; }
caption { text-align: left; font-weight: 600; font-size: 0.9375rem; padding-bottom: 8px; }
th, td { padding: 6px 0 6px 12px; text-align: right; border-top: 1px solid var(--grid); font-weight: 400; }
th:first-child { text-align: left; padding-left: 0; }
thead th { color: var(--ink-2); font-size: 0.875rem; border-top: 0; }
@media (max-width: 480px) {
  table { font-size: 0.875rem; }
  th, td { padding-left: 8px; white-space: nowrap; }
}

summary { cursor: pointer; font-weight: 600; }
form { display: grid; grid-template-columns: minmax(0, 1fr); gap: 16px; max-width: 420px; margin-top: 16px; }
form small { font-size: 0.8125rem; }
form button { justify-self: start; }
form p { margin: 0; }
</style>
</head>
<body>
<main>
  <header>
    <h1>Current meter</h1>
    <p id="status" role="status">Connecting...</p>
  </header>

  <dl class="card readings" id="readings">
    <div class="main"><dt>Current</dt><dd id="amps">-</dd></div>
    <div><dt>Voltage</dt><dd id="volts">-</dd></div>
    <div><dt>Power</dt><dd id="watts">-</dd></div>
    <div><dt>Charge</dt><dd id="charge">-</dd></div>
    <div><dt>Energy</dt><dd id="energy">-</dd></div>
    <div><dt>Time</dt><dd id="time">-</dd></div>
  </dl>

  <fieldset class="controls" id="controls">
    <label>Log <select id="log"></select></label>
    <label>Show
      <select id="range">
        <option value="0">Everything</option>
        <option value="3600">Last hour</option>
        <option value="600">Last 10 minutes</option>
        <option value="60">Last minute</option>
        <option value="zoom" hidden>Zoomed in</option>
      </select>
    </label>
    <button id="download">Download CSV</button>
    <button id="new">Start new log</button>
  </fieldset>

  <div class="charts" id="charts">
    <figure class="card">
      <figcaption><span id="ampsTitle">Current</span><small>Drag to zoom in</small></figcaption>
      <svg id="ampsChart" tabindex="0" role="img" aria-label="Current over time"><g></g><g></g></svg>
    </figure>
    <figure class="card">
      <figcaption>Voltage (V)</figcaption>
      <svg id="voltsChart" tabindex="0" role="img" aria-label="Voltage over time"><g></g><g></g></svg>
    </figure>
    <div id="tip" hidden>
      <p id="tipTime"></p>
      <div><i style="background: var(--amps)"></i><b id="tipAmps"></b><span>Current</span></div>
      <div><i style="background: var(--volts)"></i><b id="tipVolts"></b><span>Voltage</span></div>
      <div><i></i><b id="tipWatts"></b><span>Power</span></div>
    </div>
  </div>

  <div class="card">
    <table>
      <caption>In the time shown above</caption>
      <thead><tr><th></th><th>Average</th><th>Lowest</th><th>Highest</th></tr></thead>
      <tbody>
        <tr id="ampsRow"><th>Current</th><td></td><td></td><td></td></tr>
        <tr id="voltsRow"><th>Voltage</th><td></td><td></td><td></td></tr>
        <tr id="wattsRow"><th>Power</th><td></td><td></td><td></td></tr>
        <tr><th>Total</th><td colspan="3" id="total"></td></tr>
      </tbody>
    </table>
  </div>

  <details class="card" id="wifiPanel">
    <summary>WiFi</summary>
    <form id="wifi">
      <label>Networks in range
        <select id="networks"></select>
        <small>Only 2.4 GHz networks show up, because the meter can't use the others.</small>
      </label>
      <button type="button" id="scan">Scan again</button>
      <label>Name
        <input name="wifi_name" maxlength="32" autocapitalize="none" autocomplete="off" spellcheck="false">
        <small>Leave it empty to use only the meter's own hotspot.</small>
      </label>
      <label>Password
        <input name="wifi_password" type="password" minlength="8" maxlength="63" autocomplete="off">
        <small>Leave it empty if the meter already knows it.</small>
      </label>
      <button>Join</button>
      <p role="status"></p>
    </form>
  </details>

  <details class="card">
    <summary>Settings</summary>
    <form id="settings">
      <label>Seconds between log entries
        <input name="interval" type="number" min="1" max="3600" required>
        <small>At 1 second the memory holds about 2 days, and at 10 seconds about 20. Changing this starts a new log.</small>
      </label>
      <label>Shunt value in m&#8486;
        <input name="shunt" type="number" min="4.501" max="5.499" step="0.001" required>
      </label>
      <button>Save</button>
      <p role="status"></p>
    </form>
  </details>
</main>

<script>
const $ = id => document.getElementById(id);

let now = null;        // the meter's last answer
let listed = null;     // the newest log in the list
let shown = null;      // the log in the graphs: {number, date, interval, time: [], amps: [], volts: []}
let following = true;  // whether that is the log being recorded
let liveCount = 0;     // how many live readings its last entry is the average of

let zoom = null;       // the part picked by dragging: {start, end}, in seconds
let view = null;       // the part in the graphs: {start, end}, its entries: {from, to}, and the graphs' width
let hover = null;      // the entry at the pointer
let drag = null;       // the part being picked: {from, to}, in seconds

// ===== Text =====

function number(value, decimals) {
  if (Math.abs(value) < 0.5 / 10 ** decimals) value = 0;  // never "-0.00"
  return value.toLocaleString(undefined, {minimumFractionDigits: decimals, maximumFractionDigits: decimals});
}

// In mA, mV or mW below 2, like on the meter's screen.
function withUnit(value, unit, milliDecimals) {
  return Math.abs(value) < 2 ? number(value * 1000, milliDecimals) + ' m' + unit : number(value, 3) + ' ' + unit;
}
const ampsText = value => withUnit(value, 'A', 2);
const voltsText = value => withUnit(value, 'V', 1);
const wattsText = value => withUnit(value, 'W', 2);

// 3661 becomes "1:01:01", like on the meter's screen.
const timer = seconds => [Math.floor(seconds / 3600), Math.floor(seconds / 60) % 60, seconds % 60]
  .map((n, i) => i ? String(n).padStart(2, '0') : n).join(':');

// 90 becomes "1 min 30 s"
function duration(seconds) {
  const parts = [[86400, 'd'], [3600, 'h'], [60, 'min'], [1, 's']].map(([size, name]) => {
    const count = Math.floor(seconds / size);
    seconds -= count * size;
    return count ? count + ' ' + name : '';
  }).filter(Boolean);
  return parts.slice(0, 2).join(' ') || '0 s';
}

const dateText = (date, more) => new Date(date * 1000).toLocaleString([],
  {month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit', ...more});

function setStatus(text) {
  if ($('status').textContent != text) $('status').textContent = text;
}

function noAnswer() {
  setStatus('No answer from the meter. Trying again...');
  $('readings').classList.add('old');
}

// ===== Logs =====

const ask = (path, seconds) => fetch(path, {cache: 'no-store', signal: AbortSignal.timeout(seconds * 1000)});

// A log arrives as blocks of the meter's flash. The numbers here have to match LogBlock and LogEntry.
const BLOCK_BYTES = 4092, HEADER_BYTES = 28, ENTRY_BYTES = 8, NO_DATE = 0xFFFFFFFF;

async function loadLog(logNumber) {
  setStatus('Loading the log...');
  const data = new DataView(await (await ask('/log?number=' + logNumber, 60)).arrayBuffer());
  const blocks = [];
  for (let at = 0; at + BLOCK_BYTES <= data.byteLength; at += BLOCK_BYTES) blocks.push(at);
  blocks.sort((a, b) => data.getUint32(a, true) - data.getUint32(b, true));

  const log = {number: logNumber, date: 0, interval: 1, time: [], amps: [], volts: []};
  for (const block of blocks) {
    const firstSecond = data.getUint32(block + 12, true);
    log.interval = data.getUint32(block + 16, true);
    const date = data.getUint32(block + 24, true);
    if (date != NO_DATE) log.date = date;
    for (let at = HEADER_BYTES, second = firstSecond; at < BLOCK_BYTES; at += ENTRY_BYTES, second += log.interval) {
      const amps = data.getFloat32(block + at, true), volts = data.getFloat32(block + at + 4, true);
      if (!(Math.abs(amps) < 100 && Math.abs(volts) < 100)) continue;  // empty, or cut short by a power-off
      log.time.push(second);
      log.amps.push(amps);
      log.volts.push(volts);
    }
  }
  return log;
}

async function loadList() {
  const logs = new Map();
  for (const [number, date, first, end] of await (await ask('/logs', 10)).json()) {
    const log = logs.get(number) || {number, date: 0, first};
    log.date = date || log.date;
    log.end = end;
    logs.set(number, log);
  }
  logs.delete(now.log);

  const options = [...logs.values()].reverse().filter(log => log.end - log.first >= 10).map(log =>
    new Option(`${log.number}: ${log.date ? dateText(log.date) : 'no date'}, ${duration(log.end - log.first)}`, log.number));
  $('log').replaceChildren(new Option(`${now.log}: recording now`, now.log), ...options);
}

async function showLog(number) {
  $('controls').disabled = true;
  $('charts').classList.add('old');
  try {
    const log = await loadLog(number);
    if (!shown || shown.number != number) {
      zoom = null;
      if ($('range').value == 'zoom') $('range').value = 0;
    }
    hover = drag = null;
    shown = log;
    following = number == now.log;
  } finally {
    $('controls').disabled = false;
    $('charts').classList.remove('old');
    if (shown) $('log').value = shown.number;
    draw();
  }
}

function csv(log) {
  const lines = ['Date and time,Seconds,Current (mA),Voltage (V),Power (mW),Charge (mAh)'];
  let charge = 0;
  for (let i = 0; i < log.time.length; i++) {
    const amps = log.amps[i], volts = log.volts[i];
    charge += amps * log.interval / 3.6;
    let date = '';
    if (log.date) {
      const local = new Date((log.date + log.time[i]) * 1000);
      date = new Date(local - local.getTimezoneOffset() * 60000).toISOString().slice(0, 19).replace('T', ' ');
    }
    lines.push([date, log.time[i], (amps * 1000).toFixed(3), volts.toFixed(4), (amps * volts * 1000).toFixed(3), charge.toFixed(4)].join());
  }
  return lines.join('\r\n') + '\r\n';
}

// ===== Graphs =====

const LEFT = 52, RIGHT = 12, TOP = 12, BOTTOM = 26;  // pixels around the graphs
const TIME_STEPS = [1, 2, 5, 10, 20, 30, 60, 120, 300, 600, 1200, 1800, 3600, 7200, 10800, 21600, 43200, 86400];

// Each has its fixed parts in its first group, and the marks at the pointer in its second.
const charts = [{svg: $('ampsChart'), values: 'amps'}, {svg: $('voltsChart'), values: 'volts'}];

const x = time => LEFT + (time - view.start) / (view.end - view.start) * (view.width - LEFT - RIGHT);

// The first entry at or after a time
function entryAt(time) {
  let low = 0, high = shown.time.length;
  while (low < high) {
    const middle = (low + high) >> 1;
    if (shown.time[middle] < time) low = middle + 1;
    else high = middle;
  }
  return low;
}

// The visible entry nearest to a time, or null if there is none
function nearest(time) {
  if (view.from == view.to) return null;
  const after = Math.min(entryAt(time), view.to - 1), before = Math.max(after - 1, view.from);
  return time - shown.time[before] < shown.time[after] - time ? before : after;
}

// The seconds from an entry to the next one, or 0 if nothing was measured in between
function secondsToNext(i) {
  const seconds = shown.time[i + 1] - shown.time[i];
  return seconds <= Math.max(5, shown.interval * 2.5) ? seconds : 0;
}

// Rounds a range outward to clean steps.
function niceRange(low, high) {
  const rough = (high - low) / 4;
  const power = 10 ** Math.floor(Math.log10(rough));
  const step = power * [1, 2, 5, 10].find(size => size * power > rough * 0.999);
  return {low: Math.floor(low / step + 1e-6) * step, high: Math.ceil(high / step - 1e-6) * step, step};
}

function drawChart(chart, range, scale) {
  const height = chart.svg.clientHeight, right = view.width - RIGHT, bottom = height - BOTTOM;
  const y = value => bottom - (value * scale - range.low) / (range.high - range.low) * (bottom - TOP);
  chart.y = y;
  let html = '';

  const decimals = Math.max(0, -Math.floor(Math.log10(range.step) + 1e-6));
  for (let i = 0; i <= Math.round((range.high - range.low) / range.step); i++) {
    const value = range.low + i * range.step, at = y(value / scale).toFixed(1);
    html += `<line class="grid" x1="${LEFT}" x2="${right}" y1="${at}" y2="${at}"/>`;
    html += `<text x="${LEFT - 8}" y="${at}" dy="4" text-anchor="end">${number(value, decimals)}</text>`;
  }

  const step = TIME_STEPS.find(size => (view.end - view.start) / size <= (right - LEFT) / 90) || 86400;
  for (let time = Math.ceil(view.start / step) * step; time <= view.end; time += step) {
    const at = x(time);
    html += `<line class="axis" x1="${at.toFixed(1)}" x2="${at.toFixed(1)}" y1="${bottom}" y2="${bottom + 4}"/>`;
    html += `<text x="${at.toFixed(1)}" y="${height - 6}" text-anchor="${at > right - 16 ? 'end' : 'middle'}">${timer(time)}</text>`;
  }
  html += `<line class="axis" x1="${LEFT}" x2="${right}" y1="${bottom}" y2="${bottom}"/>`;

  // Each pixel column shows its lowest and highest value, so that short peaks stay visible in a long log.
  const values = shown[chart.values];
  let path = '', pen = 'M', column = -1, at = 0, low = 0, high = 0;
  const finishColumn = () => {
    if (column < 0) return;
    path += pen + at.toFixed(1) + ' ' + y(low).toFixed(1) + 'L' + at.toFixed(1) + ' ' + y(high).toFixed(1);
    pen = 'L';
  };
  for (let i = view.from; i < view.to; i++) {
    const position = x(shown.time[i]), afterGap = i > view.from && !secondsToNext(i - 1);
    if (Math.floor(position) != column || afterGap) {
      finishColumn();
      if (afterGap) pen = 'M';
      column = Math.floor(position);
      at = position;
      low = high = values[i];
    }
    low = Math.min(low, values[i]);
    high = Math.max(high, values[i]);
  }
  finishColumn();
  html += `<path class="line" stroke="var(--${chart.values})" d="${path}"/>`;
  chart.svg.firstElementChild.innerHTML = html;
}

// The line and dots at the pointer, or only dots at the newest live reading
function drawMarks() {
  const live = following && view.to == shown.time.length ? view.to - 1 : -1;
  const entry = hover ?? live;
  for (const {svg, values, y} of charts) {
    const bottom = svg.clientHeight - BOTTOM;
    let html = '';
    if (drag) {
      const left = Math.min(x(drag.from), x(drag.to)), width = Math.abs(x(drag.to) - x(drag.from));
      html += `<rect class="picked" x="${left}" y="${TOP}" width="${width}" height="${bottom - TOP}"/>`;
    }
    if (entry >= view.from && entry < view.to) {
      const at = x(shown.time[entry]).toFixed(1);
      if (hover != null) html += `<line class="axis" x1="${at}" x2="${at}" y1="${TOP}" y2="${bottom}"/>`;
      html += `<circle class="dot" fill="var(--${values})" cx="${at}" cy="${y(shown[values][entry]).toFixed(1)}" r="5"/>`;
    }
    svg.lastElementChild.innerHTML = html;
  }

  $('tip').hidden = hover == null;
  if (hover == null) return;
  const time = shown.time[hover], amps = shown.amps[hover], volts = shown.volts[hover];
  $('tipTime').textContent = timer(time) + (shown.date ? '\n' + dateText(shown.date + time, {second: '2-digit'}) : '');
  $('tipAmps').textContent = ampsText(amps);
  $('tipVolts').textContent = voltsText(volts);
  $('tipWatts').textContent = wattsText(amps * volts);

  const box = $('charts').getBoundingClientRect(), chart = $('ampsChart').getBoundingClientRect();
  const at = chart.left - box.left + x(time), width = $('tip').offsetWidth;
  const left = at < box.width / 2 ? at + 12 : at - 12 - width;
  $('tip').style.transform = `translate(${Math.max(0, Math.min(left, box.width - width))}px, ${chart.top - box.top + TOP}px)`;
}

function hideMarks() {
  hover = drag = null;
  if (view) drawMarks();
}

function draw() {
  if (!shown) return;
  const {time, amps, volts, interval} = shown;
  const first = time[0] ?? 0, last = time.at(-1) ?? 0, range = Number($('range').value);
  const start = zoom ? zoom.start : range ? Math.max(first, last - range) : first;
  const end = Math.max(zoom ? zoom.end : last, start + 10 * interval);
  view = {start, end, from: entryAt(start), to: entryAt(end + 1), width: $('ampsChart').clientWidth};
  if (hover < view.from || hover >= view.to) hover = null;

  // Counts each entry for the time until the next one, because live readings can skip a second.
  const stats = value => {
    let sum = 0, seconds = 0, low = Infinity, high = -Infinity;
    for (let i = view.from; i < view.to; i++) {
      const v = value(i), s = secondsToNext(i) || interval;
      sum += v * s;
      seconds += s;
      low = Math.min(low, v);
      high = Math.max(high, v);
    }
    return seconds ? {sum, seconds, low, high} : {sum: 0, seconds: 0, low: 0, high: 0};
  };
  const a = stats(i => amps[i]), v = stats(i => volts[i]), w = stats(i => amps[i] * volts[i]);

  for (const [row, {sum, seconds, low, high}, text] of [['ampsRow', a, ampsText], ['voltsRow', v, voltsText], ['wattsRow', w, wattsText]]) {
    [sum / seconds, low, high].forEach((value, i) => $(row).cells[i + 1].textContent = seconds ? text(value) : '-');
  }
  $('total').textContent = `${number(a.sum / 3.6, 3)} mAh, ${number(w.sum / 3600, 4)} Wh in ${timer(a.seconds)}`;

  // The current graph always includes zero. The voltage graph zooms in, but never closer than 0.1 V.
  const scale = Math.max(Math.abs(a.low), Math.abs(a.high)) < 2 ? 1000 : 1, bottom = Math.min(0, a.low);
  $('ampsTitle').textContent = scale == 1 ? 'Current (A)' : 'Current (mA)';
  drawChart(charts[0], niceRange(bottom * scale, Math.max(0, a.high, bottom + 0.0001) * scale), scale);

  const spare = Math.max(0, 0.1 - (v.high - v.low)) / 2;
  drawChart(charts[1], niceRange(v.low - spare, v.high + spare), 1);
  drawMarks();
}

for (const {svg} of charts) {
  const timeAt = event => {
    const part = (event.clientX - svg.getBoundingClientRect().left - LEFT) / (view.width - LEFT - RIGHT);
    return view.start + Math.min(1, Math.max(0, part)) * (view.end - view.start);
  };

  svg.addEventListener('pointerdown', event => {
    if (!view || event.button != 0) return;
    svg.setPointerCapture(event.pointerId);
    drag = {from: timeAt(event), to: timeAt(event)};
    hover = nearest(drag.to);
    drawMarks();
  });
  svg.addEventListener('pointermove', event => {
    if (!view) return;
    hover = nearest(timeAt(event));
    if (drag) drag.to = timeAt(event);
    drawMarks();
  });
  svg.addEventListener('pointerup', () => {
    if (!drag) return;
    const {from, to} = drag;
    drag = null;
    if (Math.abs(x(to) - x(from)) > 10) {
      zoom = {start: Math.floor(Math.min(from, to)), end: Math.ceil(Math.max(from, to))};
      $('range').value = 'zoom';
      hover = null;
    }
    draw();
  });
  svg.addEventListener('pointercancel', hideMarks);
  svg.addEventListener('pointerleave', event => { if (event.pointerType == 'mouse') hideMarks(); });
  svg.addEventListener('blur', () => { if (!drag) hideMarks(); });  // a drag on the other graph also ends up here
  svg.addEventListener('keydown', event => {
    const direction = {ArrowLeft: -1, ArrowRight: 1}[event.key];
    if (!direction || !view || view.from == view.to) return;
    event.preventDefault();
    const step = Math.ceil((view.to - view.from) / 100);
    hover = Math.min(view.to - 1, Math.max(view.from, (hover ?? view.to - 1) + direction * step));
    drawMarks();
  });
}

// After a tap on a graph its values stay, until a tap somewhere else.
addEventListener('pointerdown', event => { if (!event.target.closest('svg')) hideMarks(); });

// ===== Live readings =====

async function update() {
  const opened = !now;
  now = await (await ask('/now', 10)).json();
  // Tells the meter the time until it's sure of it, which takes 5 requests.
  for (let i = 0; i < 5 && !now.dated; i++) {
    now = await (await ask('/now?time=' + Math.floor(Date.now() / 1000), 10)).json();
  }

  setStatus(now.name + (now.supply > 4.35 ? ', on USB power' : ', battery at ' + number(now.supply, 2) + ' V'));
  $('readings').classList.remove('old');
  $('amps').textContent = ampsText(now.amps);
  $('volts').textContent = voltsText(now.volts);
  $('watts').textContent = wattsText(now.amps * now.volts);
  $('charge').textContent = number(now.mAh, 3) + ' mAh';
  $('energy').textContent = number(now.Wh, 4) + ' Wh';
  $('time').textContent = timer(now.seconds);

  if (opened) {
    $('settings').elements.interval.value = now.interval;
    $('settings').elements.shunt.value = now.shunt;
    $('wifi').elements.wifi_name.value = now.wifi;
  }
  if (listed != now.log) {
    await loadList();
    listed = now.log;
    if (shown) $('log').value = shown.number;
  }
  if (!following) return;

  // Load the log again if this page has missed a part, such as while the phone was asleep.
  const last = shown && shown.number == now.log ? shown.time.at(-1) ?? -1 : -Infinity;
  if (now.seconds - last > 5 + 2 * now.interval) return showLog(now.log);

  // Like the meter does, average the readings until it's time for the next entry.
  const {time, amps, volts} = shown, second = now.seconds - now.seconds % now.interval;
  if (second != last) {
    time.push(second);
    amps.push(0);
    volts.push(0);
    liveCount = 0;
  }
  const i = time.length - 1;
  liveCount++;
  amps[i] += (now.amps - amps[i]) / liveCount;
  volts[i] += (now.volts - volts[i]) / liveCount;
  draw();
}

// The meter answers one request at a time, so this waits while a log is loading.
async function keepUpdating() {
  const next = Date.now() + 1000;
  if (!$('controls').disabled) await update().catch(noAnswer);
  setTimeout(keepUpdating, Math.max(100, next - Date.now()));
}

// ===== Controls =====

$('log').addEventListener('change', event => showLog(Number(event.target.value)).catch(noAnswer));

$('range').addEventListener('change', () => {
  zoom = null;
  draw();
});

$('new').addEventListener('click', () => {
  following = true;
  fetch('/new', {method: 'POST'}).catch(noAnswer);
});

$('download').addEventListener('click', async () => {
  $('controls').disabled = true;
  try {
    const log = await loadLog(Number($('log').value));
    const link = document.createElement('a');
    link.href = URL.createObjectURL(new Blob([csv(log)], {type: 'text/csv'}));
    link.download = `${now.name}-log-${log.number}.csv`;
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10000);
  } catch (error) {
    noAnswer();
  }
  $('controls').disabled = false;
});

for (const form of [$('wifi'), $('settings')]) {
  const answer = form.querySelector('p');
  form.addEventListener('submit', async event => {
    event.preventDefault();
    answer.textContent = 'Saving...';
    try {
      answer.textContent = await (await fetch('/' + form.id, {method: 'POST', body: new URLSearchParams(new FormData(form))})).text();
    } catch (error) {
      answer.textContent = 'No answer from the meter, so this may not be saved.';
    }
  });
}

// ===== WiFi =====

// Lists the networks in range. A scan takes the meter a few seconds, and its hotspot can drop out meanwhile.
async function listNetworks(path) {
  $('scan').disabled = true;
  $('networks').replaceChildren(new Option('Scanning...', ''));
  let found = null;
  for (let tries = 0; !found && tries < 15; tries++) {
    if (tries) await new Promise(done => setTimeout(done, 1000));
    try {
      found = await (await ask(path, 5)).json();
      path = '/networks';
    } catch (error) { }  // try again
  }

  // A network can have several access points. This keeps the strongest one of each.
  const names = new Map();
  for (const [name, signal, open] of (found || []).sort((a, b) => b[1] - a[1])) {
    const strength = signal > -60 ? 'strong' : signal > -75 ? 'fair' : 'weak';
    if (name && !names.has(name)) names.set(name, `${name} (${strength}${open ? ', no password' : ''})`);
  }
  $('networks').replaceChildren(new Option(names.size ? 'Choose one' : 'None found', ''),
    ...[...names].map(([name, text]) => new Option(text, name)));
  const current = $('wifi').elements.wifi_name.value;
  if (names.has(current)) $('networks').value = current;
  $('scan').disabled = false;
}

$('wifiPanel').addEventListener('toggle', () => {
  if (!$('networks').length) listNetworks('/networks');
});
$('scan').addEventListener('click', () => listNetworks('/networks?again=1'));

$('networks').addEventListener('change', event => {
  if (!event.target.value) return;
  const {wifi_name, wifi_password} = $('wifi').elements;
  wifi_name.value = event.target.value;
  wifi_password.value = '';
  wifi_password.focus();
});

addEventListener('resize', draw);
keepUpdating();
</script>
</body>
</html>
)HTML";
