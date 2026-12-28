// History: Graph (three charts) and List. GET /boxes/{id}/history, newest first.
import { config, mockName } from './config.js';
import { getHistory } from './api.js';
import { ALARM, historyHeadline, historyRow, matchesFilter, gasRisingText, inLastHours, localTime } from './format.js';
import { drawChart } from './chart.js';
import { play, swapText } from './motion.js';

const $ = (id) => document.getElementById(id);
// Range chips = hours. The box can send more often than every 30 min, so we filter by time, not by count.
const HOURS = { '24h': 24, '48h': 48, '7d': 168 };
const CHARTS = ['chart-temp', 'chart-hum', 'chart-gas'];
const PAGE = 500;       // API maximum per request

let readings = [];      // rows loaded so far, newest first
let view = 'graph';
let range = '24h';
let filter = 'all';
let hasMore = false;
let revealed = false;   // the lines are drawn from left to right once per chosen range
let lastLoad = 0;       // only the newest request may change the screen

const time = (r) => new Date(r.received_at).getTime();

// Saved examples have fixed dates, so test mode shows all of them.
const inRange = (r) => mockName() !== null || inLastHours(r, HOURS[range], Date.now());

function points(rows, get, alertBits) {
  return rows.map((r) => ({
    t: time(r),
    v: get(r),
    alert: Number.isInteger(r.alarm_mask) && (r.alarm_mask & alertBits) !== 0,
    label: localTime(r.received_at).time,
  }));
}

// Next to each chart title: the newest value, or the one of the tapped reading.
function showValues(r) {
  $('now-temp').textContent = `${Number.isFinite(r.temperature_c) ? r.temperature_c.toFixed(1) : '--'} °C`;
  $('now-hum').textContent = `${Number.isFinite(r.humidity_rh) ? r.humidity_rh.toFixed(0) : '--'} %`;
  $('now-gas').textContent = gasRisingText(r).replace('Gas: ', '').replace('Gas rising', 'Rising');
}

// Readout under the charts: all values of the reading at the tapped time.
function pick(t) {
  const r = readings.find((x) => time(x) === t);
  if (!r) return;
  for (const id of CHARTS) $(id).markTime(t);
  showValues(r);
  const row = historyRow(r, config.limits);
  $('readout').textContent = `${row.time} • ${row.vals.replace('Temp: ', '').replace('Hum: ', '')} • ${gasRisingText(r)}`;
}

function renderGraph() {
  const shown = readings.filter(inRange);   // the list may hold older rows ("Load older readings")
  const temp = points(shown, (r) => (Number.isFinite(r.temperature_c) ? r.temperature_c : null), ALARM.TEMP_LOW | ALARM.TEMP_HIGH);
  const hum = points(shown, (r) => (Number.isFinite(r.humidity_rh) ? r.humidity_rh : null), ALARM.HUM_LOW | ALARM.HUM_HIGH);
  // Gas is read on every 2nd reading: readings without a gas measurement are left out
  // (they are not missing values); a sensor fault or warm-up leaves a gap.
  const gas = points(shown, (r) => (r.gas && r.gas.state === 'raw_only' && Number.isFinite(r.gas.raw_adc) ? r.gas.raw_adc : null), ALARM.GAS_RISING)
    .filter((p, i) => shown[i].gas && shown[i].gas.state !== 'not_measured_this_cycle');
  const L = config.limits;
  const reveal = !revealed;
  // Live = the box sent something in the last hour (the backend calls it offline after 60 min).
  const live = shown.length > 0 && (mockName() !== null || inLastHours(shown[0], 1, Date.now()));
  revealed = true;
  if (shown.length > 0) showValues(shown[0]);
  if (shown.length > 0) swapText($('say'), historyHeadline(shown, L));
  const to = time(shown[0]), from = time(shown[shown.length - 1]);
  const tick = (t) => { const at = localTime(new Date(t).toISOString()); return to - from <= 86_400_000 ? at.time : at.date; };
  const common = { onPick: pick, reveal, live, from, to };      // one time range, so the three charts line up
  drawChart($('chart-temp'), temp, { ...common, digits: 1, limits: [L.tempLowC, L.tempHighC], unit: ' °C', color: 'var(--temp)', height: 142 });
  drawChart($('chart-hum'), hum, { ...common, digits: 0, limits: [L.humLowRh, L.humHighRh], unit: ' %', color: 'var(--hum)', height: 112 });
  drawChart($('chart-gas'), gas, { ...common, digits: 0, limits: [], values: false, color: 'var(--gas)', height: 116, tick });
}

function renderList() {
  const rows = readings.filter((r) => matchesFilter(r, filter));
  $('list').replaceChildren(...rows.map((r) => {
    const v = historyRow(r, config.limits);
    const li = document.createElement('li');
    const top = document.createElement('div');
    top.className = 'line';
    top.append(Object.assign(document.createElement('span'), { textContent: `${v.time} · ${v.date}` }),
      Object.assign(document.createElement('span'), { className: `tag ${v.tag.kind}`, textContent: v.tag.text }));
    li.append(top,
      Object.assign(document.createElement('p'), { className: 'vals', textContent: v.vals }),
      Object.assign(document.createElement('p'), { className: 'note', textContent: v.note }));
    return li;
  }));
  $('list-empty').hidden = rows.length > 0 || readings.length === 0;
  $('more').hidden = !hasMore;
}

function render() {
  const empty = readings.length === 0;
  $('empty-text').hidden = !empty;
  if (empty) swapText($('say'), hasMore ? 'No readings in this period.' : 'Waiting for the first reading.');
  else if (view === 'list') swapText($('say'), historyHeadline(readings, config.limits));
  $('empty-text').textContent = hasMore ? 'The box has not sent any data in this period. Choose a longer one.' : 'The box has not sent any data yet.';
  $('graph-view').hidden = empty || view !== 'graph';
  $('list-view').hidden = empty || view !== 'list';
  if (empty) return;
  if (view === 'graph') renderGraph(); else renderList();
}

async function load(append) {
  const thisLoad = ++lastLoad;
  const mock = mockName() !== null;
  let loaded = append ? readings : [];
  let more = false;
  let nextPage = true;
  $('more').disabled = true;
  $('more').classList.toggle('is-busy', append);
  // A range can be longer than one page: read pages until it is complete.
  // "Load older readings" adds one page of older rows.
  while (nextPage) {
    const before = loaded.length > 0 ? loaded[loaded.length - 1].received_at : null;
    const r = await getHistory({ limit: PAGE, before });
    if (thisLoad !== lastLoad) return;
    $('error').hidden = r.kind !== 'error';
    if (r.kind === 'error') {
      $('error-text').textContent = r.message;
      $('more').disabled = false;
      $('more').classList.remove('is-busy');
      return;
    }
    const page = r.data.readings;
    const rows = append ? page : page.filter(inRange);
    loaded = loaded.concat(rows);
    // Older rows exist when this page was full or already reached past the range.
    more = page.length >= PAGE || rows.length < page.length || (mock && page.length > 0);
    nextPage = !append && !mock && page.length >= PAGE && rows.length === page.length;
  }
  $('more').disabled = false;
  $('more').classList.remove('is-busy');
  readings = loaded;
  hasMore = more;
  render();
}

function setOn(attr, value) {
  for (const b of document.querySelectorAll(`[data-${attr}]`)) { b.classList.toggle('on', b.dataset[attr] === value); b.setAttribute('aria-pressed', b.dataset[attr] === value); }
}
for (const b of document.querySelectorAll('[data-view]')) b.addEventListener('click', () => { view = b.dataset.view; setOn('view', view); render(); play($(`${view}-view`), 'rise'); });
for (const b of document.querySelectorAll('[data-range]')) b.addEventListener('click', () => { range = b.dataset.range; setOn('range', range); revealed = false; load(false); });
for (const b of document.querySelectorAll('[data-filter]')) b.addEventListener('click', () => { filter = b.dataset.filter; setOn('filter', filter); renderList(); });
$('more').addEventListener('click', () => load(true));
$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
load(false);
