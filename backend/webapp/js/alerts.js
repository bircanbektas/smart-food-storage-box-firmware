// Alerts: one card per active warning, then what is fine.
import { config, mockName } from './config.js';
import { getLatest, getAdvice } from './api.js';
import { ALARM, alertCards, connectionText, countText, gasStatusText, headline, insideLimits, meterAt } from './format.js';
import { loadPrefs } from './prefs.js';
import { keepFresh } from './motion.js';
import { setScene } from './scene.js';

const $ = (id) => document.getElementById(id);
const el = (tag, className, textContent = '') => Object.assign(document.createElement(tag), { className, textContent });
const L = config.limits;
const TEMP = ALARM.TEMP_LOW | ALARM.TEMP_HIGH, HUM = ALARM.HUM_LOW | ALARM.HUM_HIGH;

function show(state, live, title, seen, cards = [], fine = []) {
  setScene($('scene'), state, live);
  $('say').textContent = title;
  $('seen').textContent = seen;
  cards.forEach((c, i) => { c.classList.add('rise'); c.style.setProperty('--i', i); });
  $('cards').replaceChildren(...cards);
  $('fine').replaceChildren(...fine.map(([name, text]) => { const li = el('li', ''); li.append(el('b', '', name), el('span', '', text)); return li; }));
}

// A temperature or humidity warning shows the value large and where it is between the limits.
function alarm(c, d) {
  const s = el('section', 'alarm alert');
  s.append(el('h2', '', c.title));
  const temp = (c.bit & TEMP) !== 0;
  const value = temp ? d.temperature_c : (c.bit & HUM) !== 0 ? d.humidity_rh : null;
  const at = temp ? meterAt(value, L.tempLowC, L.tempHighC) : meterAt(value, L.humLowRh, L.humHighRh);
  if (at === null) s.append(...c.lines.map((t) => el('p', '', t)));
  else {
    const rail = el('div', 'rail');
    rail.append(el('i', ''));
    rail.style.setProperty('--at', `${at.toFixed(1)}%`);
    s.append(el('p', 'big', temp ? `${value.toFixed(1)} °C` : `${value.toFixed(0)} %`), rail,
      el('p', '', temp ? `The limits are ${L.tempLowC} to ${L.tempHighC} °C.` : `The limits are ${L.humLowRh} to ${L.humHighRh} %.`));
  }
  return s;
}

const within = (inside) => (inside ? 'within limits' : 'no alert yet');

// What has no warning right now.
function fineRows(d) {
  const m = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  const error = d.sensor_error === true || d.status === 'sensor_fault';
  const rows = [];
  if (!(m & TEMP) && Number.isFinite(d.temperature_c)) rows.push(['Temperature', `${d.temperature_c.toFixed(1)} °C, ${within(insideLimits(d.temperature_c, L.tempLowC, L.tempHighC))}`]);
  if (!(m & HUM) && Number.isFinite(d.humidity_rh)) rows.push(['Humidity', `${d.humidity_rh.toFixed(0)} %, ${within(insideLimits(d.humidity_rh, L.humLowRh, L.humHighRh))}`]);
  if (!(m & ALARM.GAS_RISING)) rows.push(['Gas', gasStatusText(d.gas, d.alarm_mask).replace('Gas: ', '').replace('Gas rising', 'Rising')]);
  if (!error) rows.push(['Sensors', 'All working']);
  return rows;
}

// The same reading as on the home screen, asked for as often (config.refreshMs). The cards are
// built again only for a new reading; the warnings never wait for the AI tip.
let shownKey = null;

async function refresh() {
  const r = await getLatest();
  if (r.kind !== 'ok') {
    shownKey = null;
    if (r.kind === 'error') show('off', false, 'No connection to the server.', r.message);
    else show('wait', false, 'No alerts yet.', 'The box has not sent any data.');
    return;
  }
  const d = r.data;
  const conn = connectionText(d);
  const prefs = loadPrefs();
  const all = alertCards(d, L);
  const shown = all.filter((c) => !c.bit || prefs[c.bit] !== false);       // some are switched off in Config
  const hidden = all.length - shown.length;
  const seen = hidden > 0 ? `${conn.text} • ${hidden} switched off in Config` : conn.text;
  const key = `${d.received_at}|${d.connection_status}`;
  if (key === shownKey) { $('seen').textContent = seen; return; }
  shownKey = key;
  const title = shown.length > 0 ? `${countText(shown.length)} ${shown.length === 1 ? 'needs' : 'need'} your attention.`
    : hidden > 0 ? 'No alerts shown.' : 'Nothing needs your attention.';
  show(headline(d, L).state, !conn.offline, title, seen, shown.map((c) => alarm(c, d)), conn.offline ? [] : fineRows(d));
  if (shown.length === 0) return;
  const advice = await getAdvice();                                       // can take ~10 s
  if (shownKey === key && advice.kind === 'ok' && advice.data.state === 'ready' && advice.data.summary) {
    $('cards').firstElementChild.append(el('p', 'tip rise', advice.data.summary));   // once, on the first card
  }
}

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
keepFresh(refresh, config.refreshMs);
