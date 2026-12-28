// Config & Box Status screen: alert switches, limits and the state of the box. It sends no commands to the box.
import { config, mockName } from './config.js';
import { getLatest } from './api.js';
import { batteryView, connectionText, headline } from './format.js';
import { keepFresh } from './motion.js';
import { loadPrefs, savePrefs } from './prefs.js';

const $ = (id) => document.getElementById(id);
const L = config.limits;
const PREFS = [[1, 'Temperature too low'], [2, 'Temperature too high'], [4, 'Humidity too low'], [8, 'Humidity too high'], [16, 'Gas rising']];

$('device').textContent = config.deviceId;
$('temp-limits').textContent = `${L.tempLowC} to ${L.tempHighC} °C`;
$('hum-limits').textContent = `${L.humLowRh} to ${L.humHighRh} %`;

// Alert preference switches (saved on this phone).
const prefs = loadPrefs();
$('prefs').replaceChildren(...PREFS.map(([bit, label]) => {
  const row = document.createElement('label');
  row.className = 'toggle';
  const box = Object.assign(document.createElement('input'), { type: 'checkbox', className: 'switch', checked: prefs[bit] !== false });
  box.addEventListener('change', () => { prefs[bit] = box.checked; savePrefs(prefs); });
  row.append(Object.assign(document.createElement('span'), { textContent: label }), box);
  return row;
}));

function battery(d) {
  const volts = Number.isFinite(d.battery_v) ? `${d.battery_v.toFixed(2)} V` : '';
  const b = batteryView(d);
  if (b) return `About ${b.percent} %${volts && ` (${volts})`}`;
  if (volts) return volts;
  return 'Not available yet';
}

async function update() {
  const r = await getLatest();
  if (r.kind !== 'ok') {
    $('say').textContent = r.kind === 'waiting' ? 'Waiting for the box.' : 'No connection.';
    $('seen').textContent = r.kind === 'waiting' ? 'It has not sent any data yet.' : r.message;
    return;
  }
  const d = r.data;
  const conn = connectionText(d);
  const h = headline(d, L);
  $('battery').textContent = battery(d);
  $('say').textContent = conn.offline ? 'The box is offline.' : 'The box is online.';
  $('seen').textContent = conn.offline ? 'No reading for more than 60 minutes. Check the power and the Wi-Fi.'
    : `${conn.text}. ${h.title === 'All good.' ? 'All sensors working.' : `${h.title} ${h.text}`}`;
}

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
keepFresh(update, config.refreshMs);
