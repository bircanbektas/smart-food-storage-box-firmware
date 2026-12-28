// Turns the raw API fields into text a user understands.
// Pure functions only (no screen, no network), so they are easy to test (test/test.html).

// alarm_mask bits, same as the firmware (lib/SmartBoxCore: Alarm enum).
export const ALARM = { TEMP_LOW: 1, TEMP_HIGH: 2, HUM_LOW: 4, HUM_HIGH: 8, GAS_RISING: 16 };

// Warning texts for an alarm_mask, most important first (gas, temperature, humidity).
export function alarmTexts(mask, limits) {
  const m = Number.isInteger(mask) ? mask : 0;
  const out = [];
  if (m & ALARM.GAS_RISING) out.push('Gas level in the box is rising');
  if (m & ALARM.TEMP_HIGH) out.push(`Too warm (above ${limits.tempHighC} °C)`);
  if (m & ALARM.TEMP_LOW) out.push(`Too cold (below ${limits.tempLowC} °C)`);
  if (m & ALARM.HUM_HIGH) out.push(`Too humid (above ${limits.humHighRh} %)`);
  if (m & ALARM.HUM_LOW) out.push(`Too dry (below ${limits.humLowRh} %)`);
  return out;
}

// Battery: { percent, low } or null when the box did not send a value. The backend estimates it from the voltage.
export function batteryView(d) {
  if (!Number.isFinite(d.battery_percentage)) return null;
  return { percent: d.battery_percentage, low: d.battery_percentage <= 20 };
}

// Main status card: { tone: 'ok' | 'warn' | 'error' | 'info', title, lines[] }.
export function statusView(d, limits) {
  if (d.sensor_error || d.status === 'sensor_fault') {
    return { tone: 'error', title: 'Sensor error', lines: ['The temperature/humidity sensor is not answering. Check the box.'] };
  }
  if (d.status === 'configuration_fault') {
    return { tone: 'error', title: 'Settings error', lines: ['The box firmware settings are invalid.'] };
  }
  if (d.status === 'waiting_for_data') {
    return { tone: 'info', title: 'Starting…', lines: ['The box is taking its first readings.'] };
  }
  const warnings = alarmTexts(d.alarm_mask, limits);
  if (warnings.length > 0) return { tone: 'warn', title: 'Check the box', lines: warnings };
  return { tone: 'ok', title: 'All good', lines: ['Storage conditions are within the limits.'] };
}

// True while a measured value lies inside the limits; null when it is missing.
export function insideLimits(v, low, high) {
  return Number.isFinite(v) ? v >= low && v <= high : null;
}

// The one sentence on top of the home screen and the panel: { state, title, text }.
// state = colour of the scene: 'ok', 'warn', 'wait' or 'off'. It never says anything about the food itself.
export function headline(d, limits) {
  const st = statusView(d, limits);
  if (d.connection_status === 'offline') return { state: 'off', title: 'Box offline.', text: 'No new readings.' };
  if (st.tone === 'error') return { state: 'warn', title: `${st.title}.`, text: st.title === 'Sensor error' ? 'Check the box.' : 'Check the firmware.' };
  if (st.tone === 'info') return { state: 'wait', title: 'Starting…', text: 'First reading soon.' };
  const m = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  const temp = Number.isFinite(d.temperature_c) ? `The box is at ${d.temperature_c.toFixed(1)} °C.` : 'Temperature is missing.';
  const hum = Number.isFinite(d.humidity_rh) ? `Humidity is at ${d.humidity_rh.toFixed(0)} %.` : 'Humidity is missing.';
  if (m & ALARM.GAS_RISING) return { state: 'warn', title: 'Gas is rising.', text: temp };
  if (m & ALARM.TEMP_HIGH) return { state: 'warn', title: 'Too warm.', text: temp };
  if (m & ALARM.TEMP_LOW) return { state: 'warn', title: 'Too cold.', text: temp };
  if (m & ALARM.HUM_HIGH) return { state: 'warn', title: 'Too humid.', text: hum };
  if (m & ALARM.HUM_LOW) return { state: 'warn', title: 'Too dry.', text: hum };
  // The box opens a warning only after it has checked a high value again. Until then the value may
  // already be outside the limits: no warning yet, but not "All good" either.
  const good = insideLimits(d.temperature_c, limits.tempLowC, limits.tempHighC) && insideLimits(d.humidity_rh, limits.humLowRh, limits.humHighRh) !== false;
  return { state: 'ok', title: good ? 'All good.' : 'Monitoring.', text: temp };
}

// The sentence on top of the history: the warmest reading of the chosen time.
export function historyHeadline(readings, limits) {
  const warm = readings.filter((r) => Number.isFinite(r.temperature_c));
  if (warm.length === 0) return 'No temperature values in this period.';
  const top = warm.reduce((a, b) => (b.temperature_c > a.temperature_c ? b : a));
  const cold = warm.reduce((a, b) => (b.temperature_c < a.temperature_c ? b : a));
  const at = (r) => { const t = localTime(r.received_at); return `${r.temperature_c.toFixed(1)} °C on ${t.date} at ${t.time}`; };
  if (top.temperature_c > limits.tempHighC) return `Too warm: ${at(top)}.`;
  if (cold.temperature_c < limits.tempLowC) return `Too cold: ${at(cold)}.`;
  return `Warmest ${top.temperature_c.toFixed(1)} °C, within the limits.`;
}

// "One thing in the box." / "Three things in the box."
export function countText(n) {
  const words = ['No', 'One', 'Two', 'Three', 'Four', 'Five', 'Six', 'Seven', 'Eight', 'Nine', 'Ten'];
  return `${words[n] || n} ${n === 1 ? 'thing' : 'things'}`;
}

// Header text for the connection: "Updated 2 min ago" or "Offline · last reading 64 min ago".
export function connectionText(d) {
  const min = Number.isFinite(d.last_seen_minutes) ? d.last_seen_minutes : null;
  const ago = min === null ? 'unknown' : min < 1 ? 'just now' : min === 1 ? '1 min ago' : minutesText(min) + ' ago';
  if (d.connection_status === 'offline') return { offline: true, text: `Offline · last reading ${ago}` };
  return { offline: false, text: `Updated ${ago}` };
}

function minutesText(min) {
  if (min < 60) return `${min} min`;
  const h = Math.floor(min / 60);
  return h < 24 ? `${h} h` : `${Math.floor(h / 24)} d`;
}

// A measured number, or a dash when the value is missing (never show null as 0).
export function numberText(v, digits) {
  return Number.isFinite(v) ? v.toFixed(digits) : '–';
}

// "15:31" and "22 Dec" in the phone's local time (the API sends UTC, e.g. "...12:31:48Z").
export function localTime(iso) {
  const d = new Date(iso);
  if (Number.isNaN(d.getTime())) return { time: '–', date: '' };
  const time = d.toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });
  const date = d.toLocaleDateString('en-GB', { day: 'numeric', month: 'short' });
  return { time, date };
}

// Alert cards (Figma alerts-02): one per active warning, plus offline / sensor error.
// Warnings are red cards, a sensor error is amber (as in the design).
export function alertCards(d, limits) {
  const m = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  const t = Number.isFinite(d.temperature_c) ? `${d.temperature_c.toFixed(1)} °C` : '-';
  const h = Number.isFinite(d.humidity_rh) ? `${d.humidity_rh.toFixed(1)} % RH` : '-';
  const cards = [];
  if (d.connection_status === 'offline') {
    cards.push({ kind: 'err', title: 'Box offline', lines: ['No reading for more than 60 minutes. Check the power and the Wi-Fi.'] });
  }
  if (d.sensor_error || d.status === 'sensor_fault') {
    cards.push({ kind: 'warn', title: 'Sensor error', lines: ['Sensor malfunction detected', 'Readings temporarily unavailable • Check sensor connection'] });
  }
  if (m & ALARM.GAS_RISING) cards.push({ bit: 16, kind: 'err', title: 'Gas rising', lines: ['The gas level in the box is clearly above its normal level.'] });
  if (m & ALARM.TEMP_HIGH) cards.push({ bit: 2, kind: 'err', title: 'Temperature too high', lines: [`High temperature detected: ${t}`, `(Exceeds normal ${limits.tempLowC}–${limits.tempHighC} °C range)`] });
  if (m & ALARM.TEMP_LOW) cards.push({ bit: 1, kind: 'err', title: 'Temperature too low', lines: [`Low temperature detected: ${t}`, `(Below normal ${limits.tempLowC}–${limits.tempHighC} °C range)`] });
  if (m & ALARM.HUM_HIGH) cards.push({ bit: 8, kind: 'err', title: 'Humidity too high', lines: [`High humidity detected: ${h}`, `(Exceeds normal ${limits.humLowRh}–${limits.humHighRh}% range)`] });
  if (m & ALARM.HUM_LOW) cards.push({ bit: 4, kind: 'err', title: 'Humidity too low', lines: [`Low humidity detected: ${h}`, `(Below normal ${limits.humLowRh}–${limits.humHighRh}% range)`] });
  return cards;
}

// Short warning names for the badge of a history card, e.g. "Gas rising (16)".
const SHORT = [[16, 'Gas rising'], [2, 'Too warm'], [1, 'Too cold'], [8, 'Too humid'], [4, 'Too dry']];

// Gas text in the history list: the raw ADC value is labelled "raw" (it is not ppm).
export function gasListText(gas) {
  if (!gas) return 'Gas: -';
  if (gas.state === 'raw_only' && Number.isFinite(gas.raw_adc)) return `Gas: ${gas.raw_adc} (raw)`;
  if (gas.state === 'warming') return 'Gas: warming up';
  if (gas.state === 'fault') return 'Gas: sensor error';
  if (gas.state === 'disabled') return 'Gas: off';
  return 'Gas: -';   // not measured in this cycle (gas is read on every 2nd reading)
}

// Gas text for the system status card: a clear yes/no instead of the raw ADC value.
export function gasStatusText(gas, mask) {
  const state = gas && gas.state;
  if (state !== 'raw_only' && state !== 'not_measured_this_cycle') return gasListText(gas);
  return `Gas rising: ${Number.isInteger(mask) && (mask & ALARM.GAS_RISING) !== 0 ? 'yes' : 'no'}`;
}

// True when the reading arrived in the last `hours` hours before `now` (ms).
export function inLastHours(r, hours, now) {
  return new Date(r.received_at).getTime() >= now - hours * 3600_000;
}

// One card of the history list (Figma "Sensor Readings History", list view).
export function historyRow(r, limits) {
  const mask = Number.isInteger(r.alarm_mask) ? r.alarm_mask : 0;
  const error = r.sensor_error === true || r.status === 'sensor_fault';
  const partial = !Number.isFinite(r.temperature_c) || !Number.isFinite(r.humidity_rh);
  const d = new Date(r.received_at);
  const ok = !Number.isNaN(d.getTime());
  const dash = (v, digits) => (Number.isFinite(v) ? v.toFixed(digits) : '-');
  let tag;
  if (error) tag = { kind: 'err', text: 'Sensor error' };
  else if (mask !== 0) {
    const first = SHORT.find(([bit]) => mask & bit);
    tag = { kind: 'warn', text: `${first ? first[1] : 'Warning'} (${mask})` };
  } else if (partial) tag = { kind: 'partial', text: 'Partial data' };
  else tag = { kind: 'ok', text: 'Normal' };
  const warnings = alarmTexts(mask, limits);
  return {
    time: ok ? d.toLocaleTimeString('en-GB') : '-',
    date: ok ? d.toLocaleDateString('en-GB', { day: 'numeric', month: 'short' }) : '',
    vals: `Temp: ${dash(r.temperature_c, 1)} °C • Hum: ${dash(r.humidity_rh, 1)} %RH`,
    note: `${gasRisingText(r)} • ${error ? 'Readings unavailable' : warnings.length ? warnings.join(' • ') : 'No alerts'}`,
    tag,
    tone: error ? 'err' : mask !== 0 ? 'warn' : 'ok',
  };
}

// "Tomatoes (500 g)", or only the name when no quantity was entered.
export function itemText(item) {
  return Number.isFinite(item.quantity_g) ? `${item.name} (${item.quantity_g} g)` : item.name;
}

// "today", "yesterday" or "3 days ago" by calendar day on the phone.
export function daysAgo(iso, now = new Date()) {
  const day = (d) => Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()) / 86_400_000;
  const n = day(now) - day(new Date(iso));
  if (!(n > 0)) return 'today';
  return n === 1 ? 'yesterday' : `${n} days ago`;
}

// Context chips of the AI advice card: what the advice is based on.
// The item chip is hidden while inputs.item is null; missing values are a dash, never zero.
export function adviceChips(inputs) {
  if (!inputs) return [];
  const gas = inputs.gas_state === 'warming' ? 'Gas: warming up' : `Gas rising: ${inputs.gas_rising ? 'yes' : 'no'}`;
  const it = inputs.item;
  const item = it && it.name ? `Item: ${it.name}${Number.isFinite(it.quantity_g) ? ` ${it.quantity_g} g` : ''}` : 'Item: None';
  return [gas, item];
}

// "Gas rising: yes/no" for one reading. The warning (bit 16) stays on in readings without a
// gas measurement; without a measurement and without the warning we show "Gas: --".
export function gasRisingText(r) {
  const rising = Number.isInteger(r.alarm_mask) && (r.alarm_mask & ALARM.GAS_RISING) !== 0;
  if (rising) return 'Gas rising: yes';
  const st = r.gas && r.gas.state;
  if (st === 'raw_only') return 'Gas rising: no';
  if (st === 'warming') return 'Gas: warming up';
  if (st === 'fault') return 'Gas: sensor error';
  return 'Gas: --';
}

// Tile status line (Figma): "Optimal (0–8)" / "Normal (20–95)", or the warning.
export function tileSub(kind, d, limits) {
  const m = Number.isInteger(d.alarm_mask) ? d.alarm_mask : 0;
  if (kind === 'temp') {
    if (m & ALARM.TEMP_HIGH) return { text: 'Too warm', tone: 'warn' };
    if (m & ALARM.TEMP_LOW) return { text: 'Too cold', tone: 'warn' };
    return Number.isFinite(d.temperature_c) ? { text: `Optimal (${limits.tempLowC}–${limits.tempHighC})`, tone: 'ok' } : { text: '', tone: '' };
  }
  if (m & ALARM.HUM_HIGH) return { text: 'Too humid', tone: 'warn' };
  if (m & ALARM.HUM_LOW) return { text: 'Too dry', tone: 'warn' };
  return Number.isFinite(d.humidity_rh) ? { text: `Normal (${limits.humLowRh}–${limits.humHighRh})`, tone: 'ok' } : { text: '', tone: '' };
}

// Place of a value on the small bar in a tile, in percent. The limits are at 20 % and 80 %;
// a value far outside stays at the end of the bar.
export function meterAt(v, low, high) {
  if (!Number.isFinite(v)) return null;
  return Math.min(100, Math.max(0, 20 + ((v - low) / (high - low)) * 60));
}

// History filter chips: 'all', 'alerts' (any warning) or 'errors' (sensor error).
export function matchesFilter(r, filter) {
  if (filter === 'errors') return r.sensor_error === true || r.status === 'sensor_fault';
  if (filter === 'alerts') return Number.isInteger(r.alarm_mask) && r.alarm_mask !== 0;
  return true;
}

// Home tile value as in the Figma design: "4.2°C", or "--°C" when the value is missing.
export function tileText(v, digits, unit) {
  return `${Number.isFinite(v) ? v.toFixed(digits) : '--'}${unit}`;
}

// Gas tile. The raw value is an ADC count, not ppm, so we show words, not a concentration.
export function gasView(gas, mask) {
  const state = gas && gas.state;
  const rising = Number.isInteger(mask) && (mask & ALARM.GAS_RISING) !== 0;
  switch (state) {
    case 'raw_only':
      return { text: rising ? 'Rising' : 'Normal', sub: 'checked hourly', alert: rising };
    case 'not_measured_this_cycle':
      return { text: rising ? 'Rising' : 'Normal', sub: 'checked hourly', alert: rising };
    case 'warming':
      return { text: 'Warming up', sub: 'sensor starting', alert: false };
    case 'fault':
      return { text: 'Error', sub: 'gas sensor', alert: true };
    case 'disabled':
      return { text: 'Off', sub: 'gas sensor', alert: false };
    default:
      return { text: '–', sub: 'no data', alert: false };
  }
}

// GET /conditions for the panel under the box. About the storage, never about the food.
// `part` fills the bar: time outside the limits, full at 2 h (then the state is "poor").
export function conditionsView(c) {
  const word = { within_limits: 'Within limits', check: 'Check', poor: 'Poor' }[c && c.state];
  if (!word) return null;
  return { word, tone: c.state === 'within_limits' ? 'ok' : 'warn', reason: c.reason, part: Math.min(1, (c.outside_minutes || 0) / 120) };
}

// GET /freshness, one item. An estimate of when to look at the food again, never a verdict about it.
export function freshnessView(f) {
  const word = { on_track: 'On track', check_soon: 'Check soon', check_now: 'Check now' }[f.state] || 'Date needed';
  const tone = f.state === 'on_track' ? 'ok' : f.state ? 'warn' : 'unknown';
  return { word, tone, now: f.state === 'check_now', part: f.track ? f.track.part : 0, mark: f.track ? f.track.soon_from : 1 };
}
