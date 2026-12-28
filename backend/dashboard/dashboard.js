// Live panel for the presentation. Shares box ID, limits, texts and chart with the web app.
import { config } from '/app/js/config.js';
import { getLatest, getAdvice, getFreshness, getHistory, getItems } from '/app/js/api.js';
import { drawChart } from '/app/js/chart.js';
import { ALARM, alarmTexts, batteryView, freshnessView, gasStatusText, gasView, headline, itemText, localTime } from '/app/js/format.js';
import { play, roll, swapText, writeWords } from '/app/js/motion.js';
import { createAir, setScene } from '/app/js/scene.js';
import { createBox } from '/app/js/box.js';

const POLL_MS = 3000;
// A longer pause means the box was off (the backend calls it offline after 60 min).
const SESSION_GAP_MS = 60 * 60_000;

const $ = (id) => document.getElementById(id);
const limits = config.limits;
const TEMP_LIMITS = `Limits ${limits.tempLowC} to ${limits.tempHighC} °C`;
const HUM_LIMITS = `Limits ${limits.humLowRh} to ${limits.humHighRh} %`;
const box = createBox($('box'));
const setAir = createAir($('air'), 0.35);
let shownReading = null;       // received_at of the reading on the screen
let battery = null;            // { percent, low } or null
let shownAdvice = null;        // reading, connection status and item the advice belongs to
let activeItem = null;         // newest item in the box
let firstItems = true;
let session = [];              // readings since the box was last switched on, newest first

// Readings from the newest one back to the first long pause.
function currentSession(readings) {
  const time = (r) => new Date(r.received_at).getTime();
  const end = readings.findIndex((r, i) => i > 0 && time(readings[i - 1]) - time(r) > SESSION_GAP_MS);
  return end === -1 ? readings : readings.slice(0, end);
}

function say(state, live, title, text) {
  setScene($('scene'), state, live);
  box.lamp(state === 'ok' || state === 'warn' ? state : 'off');
  swapText($('say-title'), title);
  swapText($('say-text'), text);
}

function ago(iso) {
  const s = Math.max(0, Math.round((Date.now() - new Date(iso).getTime()) / 1000));
  if (s < 60) return `${s} s ago`;
  if (s < 3600) return `${Math.floor(s / 60)} min ago`;
  return s < 86400 ? `${Math.floor(s / 3600)} h ago` : `${Math.floor(s / 86400)} d ago`;
}

function showSeen() {
  $('seen').textContent = shownReading ? `Last reading ${ago(shownReading)}${battery ? ` • Battery ${battery.percent} %` : ''}` : '';
}

function renderSensor(id, value, digits, unit, mask, bits, normal) {
  roll($(`${id}-value`), `${Number.isFinite(value) ? value.toFixed(digits) : '--'}${unit}`);
  const warnings = alarmTexts(mask & bits, limits);
  $(`${id}-row`).classList.toggle('alert', warnings.length > 0);
  $(`${id}-note`).textContent = warnings[0] || normal;
}

function renderReading(d) {
  battery = batteryView(d);
  const offline = d.connection_status === 'offline';
  const mask = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  const h = headline(d, limits);
  say(h.state, !offline, h.title, h.text);
  setAir({ humidity: d.humidity_rh, live: !offline, rising: (mask & ALARM.TEMP_HIGH) !== 0 });
  $('node-box').classList.toggle('on', !offline);
  renderSensor('temp', d.temperature_c, 1, ' °C', mask, ALARM.TEMP_LOW | ALARM.TEMP_HIGH, TEMP_LIMITS);
  renderSensor('hum', d.humidity_rh, 0, ' %', mask, ALARM.HUM_LOW | ALARM.HUM_HIGH, HUM_LIMITS);
  const gas = gasView(d.gas, mask);
  roll($('gas-value'), gas.text === '–' ? '--' : gas.text);
  $('gas-row').classList.toggle('alert', gas.alert);
  $('gas-note').textContent = gasStatusText(d.gas, d.alarm_mask).startsWith('Gas rising') ? gasStatusText(d.gas, d.alarm_mask) : '';
}

let revealed = false;          // the lines are drawn from left to right once

function renderCharts() {
  const reveal = !revealed && session.length > 0;
  revealed = revealed || reveal;
  const live = $('scene').classList.contains('live');
  if (session.length === 0) return;
  const to = new Date(session[0].received_at).getTime(), from = new Date(session[session.length - 1].received_at).getTime();
  const draw = (id, get, bits, unit, digits, lines, color, axis) => {
    const svg = $(`${id}-chart`);
    const box = svg.getBoundingClientRect();
    if (box.width === 0) return;
    const points = session.map((r) => ({
      t: new Date(r.received_at).getTime(), v: get(r), alert: (r.alarm_mask & bits) !== 0, label: localTime(r.received_at).time,
    }));
    drawChart(svg, points, { height: Math.max(70, (390 * box.height) / box.width), digits, limits: lines, unit, color, from, to, reveal, live,
      tick: axis ? (t) => localTime(new Date(t).toISOString()).time : null });
  };
  draw('temp', (r) => r.temperature_c, ALARM.TEMP_LOW | ALARM.TEMP_HIGH, ' °C', 1, [limits.tempLowC, limits.tempHighC], 'var(--temp)', false);
  draw('hum', (r) => r.humidity_rh, ALARM.HUM_LOW | ALARM.HUM_HIGH, ' %', 0, [limits.humLowRh, limits.humHighRh], 'var(--hum)', true);
}

async function loadCharts() {
  const r = await getHistory({ limit: 500 });
  if (r.kind !== 'ok') return;
  session = currentSession(r.data.readings);
  renderCharts();
}

async function loadAdvice(key) {
  shownAdvice = key;
  $('ai-summary').textContent = 'Preparing storage advice…';
  $('ai-summary').classList.add('busy-text');
  const r = await getAdvice();
  if (shownAdvice !== key) return;       // a newer reading arrived while the AI was answering
  $('ai-summary').classList.remove('busy-text');
  if (r.kind === 'ok' && r.data.state === 'waiting_for_data') writeWords($('ai-summary'), 'Waiting for sensor readings to generate storage insights.');
  else writeWords($('ai-summary'), (r.kind === 'ok' && r.data.summary) || 'Storage advice unavailable right now.');
  if (r.kind === 'ok' && r.data.disclaimer) $('ai-disclaimer').textContent = r.data.disclaimer;
}

// One line under the tip: the freshness estimate of the active item.
async function showFreshness() {
  const r = await getFreshness();
  const f = r.kind === 'ok' ? r.data.items[0] : null;
  $('ai-fresh').hidden = !f;
  if (!f) return;
  const v = freshnessView(f);
  $('ai-fresh').className = v.tone;
  swapText($('ai-fresh'), `Freshness: ${v.word} • ${f.reasons[0]}`);
}

async function mqttConnected() {
  try { return (await (await fetch('/health', { cache: 'no-store' })).json()).mqtt_subscribed === true; } catch { return false; }
}

async function poll() {
  const [r, mqtt, items] = await Promise.all([getLatest(), mqttConnected(), getItems()]);
  if (items.kind === 'ok') {
    activeItem = items.data.items[0] || null;
    box.show(activeItem ? activeItem.name : null, { open: !firstItems });   // an item added on a phone drops into the box here
    firstItems = false;
    $('ai-item').textContent = activeItem ? itemText(activeItem) : '';
  }
  $('node-mqtt').classList.toggle('on', mqtt);
  $('node-backend').classList.toggle('on', r.kind !== 'error');
  if (r.kind === 'error') {
    say('off', false, 'No connection', 'to the server.');
    setAir({ humidity: null, live: false, rising: false });
    $('node-box').classList.remove('on');
    return;
  }
  if (r.kind === 'waiting') {
    say('wait', false, 'Waiting for the', 'first reading.');
    setAir({ humidity: null, live: false, rising: false });
    if (shownAdvice !== 'waiting') loadAdvice('waiting');
    return;
  }
  renderReading(r.data);
  const at = r.data.received_at;
  if (at !== shownReading) {
    if (shownReading !== null) play($('scene'), 'arrived');
    shownReading = at;
    showSeen();
    loadCharts();
  }
  const key = `${at}|${r.data.connection_status}|${activeItem ? activeItem.id : ''}`;
  if (key !== shownAdvice) { loadAdvice(key); showFreshness(); }
}

async function run() {
  await poll();
  setTimeout(run, POLL_MS);
}

$('temp-note').textContent = TEMP_LIMITS;
$('hum-note').textContent = HUM_LIMITS;
setInterval(showSeen, 1000);
// The space for the charts also changes with the length of the AI text.
const chartSize = new ResizeObserver(renderCharts);
for (const id of ['temp-chart', 'hum-chart']) chartSize.observe($(id));
run();
