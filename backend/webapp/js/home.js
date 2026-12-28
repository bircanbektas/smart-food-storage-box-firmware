// Home screen: the lit box, the latest reading and the AI recommendation.
import { config, mockName } from './config.js';
import { getLatest, getAdvice, getFreshness, getItems, refreshAdvice } from './api.js';
import { ALARM, batteryView, headline, connectionText, tileText, gasView, adviceChips, localTime, tileSub, freshnessView, gasStatusText, insideLimits, itemText, meterAt } from './format.js';
import { calm, keepFresh, play, roll, swapText, writeWords } from './motion.js';
import { createAir, setScene } from './scene.js';
import { createBox } from './box.js';

const $ = (id) => document.getElementById(id);
const box = createBox($('box'));
const setAir = createAir($('air'), 0.45);
const L = config.limits;
$('temp-high').textContent = `${L.tempHighC}°`;
$('temp-low').textContent = `${L.tempLowC}°`;

function say(state, live, title, seen) {
  setScene($('scene'), state, live);
  box.lamp(state === 'ok' || state === 'warn' ? state : 'off');
  document.querySelector('.pair').classList.toggle('live', live);
  swapText($('say-title'), title);
  $('seen').textContent = seen;
}

// ---- latest reading ----
let shownReading = null;       // received_at of the reading on the screen

function setMark(id, at) {     // the mark on a scale; no value = no mark
  $(id).classList.toggle('none', at === null);
  if (at !== null) $(id).style.setProperty('--at', id === 'temp-rail' ? at.toFixed(1) : `${at.toFixed(1)}%`);
}

// In words where the value is: "Too warm", "Within 0 to 8 °C", or not yet confirmed by the box.
function words(kind, d, v, low, high, unit) {
  const s = tileSub(kind, d, L);
  if (s.tone === 'warn') return `${s.text}, limits ${low} to ${high} ${unit}`;
  const inside = insideLimits(v, low, high);
  return inside === null ? 'No value' : `${inside ? 'Within' : 'Outside'} ${low} to ${high} ${unit}`;
}

function renderReading(d) {
  const mask = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  const conn = connectionText(d);
  const h = headline(d, L);
  say(h.state, !conn.offline, h.title.replace('.', ''), `${conn.text}${d.simulated === true ? ' • demo data' : ''}`);
  setAir({ humidity: d.humidity_rh, live: !conn.offline, rising: (mask & ALARM.TEMP_HIGH) !== 0 });

  // The bell shows a red dot while there is something to look at.
  const attention = h.state === 'warn' || h.state === 'off';
  if (attention && !$('bell').classList.contains('has-dot')) play($('bell'), 'ringing');
  $('bell').classList.toggle('has-dot', attention);
  $('bell').setAttribute('aria-label', attention ? 'Alerts and notifications: something needs attention' : 'Alerts and notifications');

  const battery = batteryView(d);
  $('battery').hidden = battery === null;
  if (battery) {
    $('battery').classList.toggle('low', battery.low);
    $('battery-fill').setAttribute('width', (18 * battery.percent) / 100);
    $('battery-text').textContent = `${battery.percent} %`;
    $('battery').setAttribute('aria-label', `Battery of the box, about ${battery.percent} percent`);
  }

  roll($('temp-value'), tileText(d.temperature_c, 1, ''));
  roll($('hum-value'), tileText(d.humidity_rh, 0, ' %'));
  setMark('temp-rail', meterAt(d.temperature_c, L.tempLowC, L.tempHighC));
  setMark('hum-rail', meterAt(d.humidity_rh, L.humLowRh, L.humHighRh));
  $('temp-name').textContent = conn.offline ? 'Last measured temperature' : 'Temperature in the box';
  $('temp-row').classList.toggle('alert', tileSub('temp', d, L).tone === 'warn');
  $('hum-row').classList.toggle('alert', tileSub('hum', d, L).tone === 'warn');
  $('temp-sub').textContent = words('temp', d, d.temperature_c, L.tempLowC, L.tempHighC, '°C');
  $('hum-sub').textContent = words('hum', d, d.humidity_rh, L.humLowRh, L.humHighRh, '%');
  const g = gasView(d.gas, mask);
  roll($('gas-value'), g.text === '–' ? '--' : g.text);
  $('gas-row').classList.toggle('alert', g.alert);
  $('gas-wave').classList.toggle('none', g.text !== 'Normal' && g.text !== 'Rising');
  const rising = gasStatusText(d.gas, d.alarm_mask);
  $('gas-sub').textContent = rising.startsWith('Gas rising') ? rising : '';
  // A reading that arrives while the screen is open: the lamp flashes and the light runs over the values.
  if (shownReading && shownReading !== d.received_at) play($('scene'), 'arrived');
  shownReading = d.received_at;
}

function renderWaiting() {
  say('wait', false, 'Waiting for the first reading', 'Check that it is powered on and connected to Wi-Fi.');
  setAir({ humidity: null, live: false, rising: false });
  for (const [id, text] of [['temp-value', '--'], ['hum-value', '-- %'], ['gas-value', '--']]) $(id).textContent = text;
  for (const id of ['temp', 'hum', 'gas']) { $(`${id}-row`).classList.remove('alert'); $(`${id}-sub`).textContent = ''; }
  for (const id of ['temp-rail', 'hum-rail']) setMark(id, null);
  $('gas-wave').classList.add('none');
  $('bell').classList.remove('has-dot');
  $('battery').hidden = true;
  shownReading = 'none yet';
}

function renderNoConnection(message) {
  say('off', false, 'No connection', message);
  setAir({ humidity: null, live: false, rising: false });
}

function renderItem(item, open) {
  box.show(item ? item.name : null, { open });
  $('holds').hidden = !item;
  $('holds').textContent = item ? itemText(item).replace(' (', ', ').replace(')', '') : '';
}

// A tap on the box: the lid opens, then the items inside are shown.
$('box-link').addEventListener('click', (event) => {
  if (event.metaKey || event.ctrlKey || calm()) return;
  event.preventDefault();
  box.open();
  setTimeout(() => { location.href = $('box-link').href; }, 340);
});
window.addEventListener('pageshow', (event) => { if (event.persisted) $('box').classList.remove('opening'); });

// ---- AI recommendation (GET /advice, POST /advice/refresh); "source" is never shown ----
const UNAVAILABLE = 'Storage advice unavailable right now.';
let adviceForReading;          // reading, connection status and item the shown advice belongs to
let activeItem = null;         // newest item in the box; the advice is about it
let refreshAt = null;          // time when "Refresh" works again (ms)

// Shows the advice text; it rises in when it is a new one.
function setSummary(text) {
  $('ai-summary').classList.remove('busy-text');
  $('ai-card').classList.remove('thinking');
  writeWords($('ai-summary'), text);
}

function preparing() {
  $('ai-summary').textContent = 'Preparing storage advice…';
  $('ai-summary').classList.add('busy-text');
  $('ai-card').classList.add('thinking');
}

function renderAdvice(a) {
  $('ai-note').hidden = true;
  if (a.state === 'waiting_for_data') setSummary('Waiting for sensor readings to generate storage insights.');
  else if (a.state === 'unavailable' || !a.summary) setSummary(UNAVAILABLE);
  else setSummary(a.summary);
  $('ai-based').textContent = [...adviceChips(a.inputs), ...(a.generated_at ? [`Updated ${localTime(a.generated_at).time}`] : [])].join(' • ');
  $('ai-disclaimer').textContent = a.disclaimer || 'Storage guidance only. This is not a food-safety check.';
  refreshAt = a.refresh_available_at ? new Date(a.refresh_available_at).getTime() : null;
  $('ai-refresh').hidden = a.state !== 'ready';
}

function adviceUnavailable() {
  setSummary(UNAVAILABLE);
  $('ai-based').textContent = '';
  $('ai-refresh').hidden = true;
}

// Under the tip: the freshness estimate of the item the tip is about. A tap opens its details.
function renderFreshness(f) {
  $('ai-fresh').hidden = !f;
  if (!f) return;
  const v = freshnessView(f);
  $('ai-fresh').href = `item.html?${new URLSearchParams({ id: f.item.id, ...(mockName() && { mock: mockName() }) })}`;
  $('ai-fresh').className = `ai-fresh gauge ${v.tone === 'warn' ? 'alert' : v.tone}${v.now ? ' now' : ''}`;
  $('ai-fresh').style.setProperty('--mark', v.mark);
  $('ai-fresh-item').textContent = `Freshness of ${f.item.name}`;
  swapText($('ai-fresh-word'), v.word);
  $('ai-fresh-reason').textContent = f.reasons[0];
  requestAnimationFrame(() => $('ai-fresh').style.setProperty('--part', v.part));      // the bar grows from empty
}

async function loadAdvice() {
  preparing();                             // the first call can take ~10 s
  const r = await getAdvice();
  if (r.kind === 'ok') renderAdvice(r.data); else adviceUnavailable();
}

$('ai-refresh').addEventListener('click', async () => {
  const note = $('ai-note');
  const tooEarly = (seconds) => { note.textContent = `You can refresh again in ${Math.max(1, Math.ceil(seconds / 60))} min.`; note.hidden = false; };
  if (refreshAt && Date.now() < refreshAt) { tooEarly((refreshAt - Date.now()) / 1000); return; }
  $('ai-refresh').disabled = true;
  $('ai-refresh').classList.add('is-busy');
  preparing();
  const r = await refreshAdvice();
  $('ai-refresh').classList.remove('is-busy');
  $('ai-refresh').disabled = false;
  if (r.kind === 'ok') renderAdvice(r.data);
  else if (r.kind === 'too-early') { await loadAdvice(); tooEarly(r.seconds); }
  else adviceUnavailable();
});

// ---- refresh loop ----
let firstLoad = true;           // an item changed on another phone opens the box, the first one does not
async function refresh() {
  const [r, items, freshness] = await Promise.all([getLatest(), getItems(), getFreshness()]);
  if (freshness.kind === 'ok') renderFreshness(freshness.data.items[0]);
  if (items.kind === 'ok') {
    activeItem = items.data.items[0] || null;
    renderItem(activeItem, !firstLoad);
    firstLoad = false;
  }
  if (r.kind === 'error') renderNoConnection(r.message);
  if (r.kind === 'waiting') renderWaiting();
  if (r.kind === 'ok') renderReading(r.data);
  // Ask for advice again when a new reading has arrived, the box went offline, the item or its estimate changed
  // (the backend caches the advice per reading).
  const readingAt = r.kind === 'ok' ? `${r.data.received_at}|${r.data.connection_status}|${activeItem ? activeItem.id : ''}|${freshness.kind === 'ok' && freshness.data.items[0] ? freshness.data.items[0].state : ''}` : r.kind;
  if (readingAt !== adviceForReading) {
    adviceForReading = readingAt;
    if (r.kind === 'error') adviceUnavailable(); else loadAdvice();
  }
}

$('mock-note').hidden = mockName() === null;
// Keep test mode when moving between screens.
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
keepFresh(refresh, config.refreshMs);
