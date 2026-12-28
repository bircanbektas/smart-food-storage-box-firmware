// Reads data from the backend REST API (contract: P11_REST_API_Contract.md).
// Every function returns a plain result object, never throws:
//   { kind: 'ok', data }        -> a reading was found
//   { kind: 'waiting' }         -> 404: the box has not sent anything yet
//   { kind: 'error', message }  -> network or server problem
import { config, mockName } from './config.js';

async function getJson(url, init = {}) {
  let response;
  try {
    response = await fetch(url, { cache: 'no-store', ...init });
  } catch {
    return { kind: 'error', message: 'Cannot reach the server. Check the connection.' };
  }
  if (response.status === 404) return { kind: 'waiting' };
  if (response.status === 429) {
    let seconds = 300;
    try { seconds = Number((await response.json()).retry_after_seconds) || 300; } catch { /* keep 300 */ }
    return { kind: 'too-early', seconds };
  }
  if (!response.ok) return { kind: 'error', status: response.status, message: `Server error (${response.status}).` };
  try {
    return { kind: 'ok', data: await response.json() };
  } catch {
    return { kind: 'error', message: 'The server sent an unreadable answer.' };
  }
}

// GET /boxes/{device_id}/latest
export async function getLatest() {
  const mock = mockName();
  if (mock) {
    // Saved example responses in /mock (the 404 example is a "waiting" box).
    if (mock === '404') return { kind: 'waiting' };
    return getJson(`mock/latest-${mock}.json`);
  }
  return getJson(`${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/latest`);
}

// GET /boxes/{device_id}/advice  (API v1.0, Umut and Mert, 22.12.2026)
// Can take up to ~10 s after a new reading (the backend asks the AI then).
const WAITING_ADVICE = { state: 'waiting_for_data', summary: null, inputs: null };
export async function getAdvice() {
  const mock = mockName();
  const r = mock
    ? await getJson(`mock/advice-${mock}.json`)
    : await getJson(`${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/advice`);
  if (r.kind === 'waiting') return { kind: 'ok', data: WAITING_ADVICE };
  return r;
}

// POST /boxes/{device_id}/advice/refresh  -> new advice, or 429 "too early" (max. once per 5 min).
export async function refreshAdvice() {
  if (mockName()) {
    const r = await getJson('mock/advice-refresh-429.json');
    return r.kind === 'ok' ? { kind: 'too-early', seconds: Number(r.data.retry_after_seconds) || 300 } : r;
  }
  return getJson(`${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/advice/refresh`, { method: 'POST' });
}

// ---- food items ----
const itemsUrl = () => `${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/items`;
const TEST_MODE = { kind: 'error', message: 'Test mode: nothing is saved.' };

// GET /boxes/{device_id}/items -> items in the box, newest first (the first one is the active item).
export function getItems() {
  return getJson(mockName() ? 'mock/items.json' : itemsUrl());
}

// GET /boxes/{device_id}/items/history -> removed items, last removed first.
export function getRemovedItems() {
  return getJson(mockName() ? 'mock/items-history.json' : `${itemsUrl()}/history`);
}

// GET /boxes/{device_id}/conditions -> how the active item has been stored, or null when it is not known.
export async function getConditions() {
  if (mockName()) return null;
  const r = await getJson(`${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/conditions`);
  return r.kind === 'ok' && r.data.state ? r.data : null;
}

// POST /boxes/{device_id}/items { name, quantity_g, label_date, opened_on }
export async function addItem(name, quantityG, dates) {
  if (mockName()) return TEST_MODE;
  const r = await getJson(itemsUrl(), {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ name, quantity_g: quantityG, ...dates }),
  });
  if (r.status === 409) return { kind: 'error', message: 'The box is full. Remove an item first.' };
  if (r.status === 422) return { kind: 'error', message: 'Use a food name with letters and numbers, and a quantity up to 100 kg.' };
  return r;
}

// POST /boxes/{device_id}/items/{id}/remove -> the item moves to the storage history.
export async function removeItem(id) {
  if (mockName()) return TEST_MODE;
  return getJson(`${itemsUrl()}/${id}/remove`, { method: 'POST' });
}

// GET /boxes/{device_id}/freshness -> { items: [{ item, state, reasons, track, check, photos ... }] }, newest first.
export function getFreshness() {
  return getJson(mockName() ? 'mock/freshness.json' : `${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/freshness`);
}

async function change(path, init) {
  if (mockName()) return TEST_MODE;
  try {
    const response = await fetch(`${itemsUrl()}/${path}`, { method: 'POST', ...init });
    return response.ok ? { kind: 'ok' } : { kind: 'error', status: response.status };
  } catch {
    return { kind: 'error', message: 'Cannot reach the server. Check the connection.' };
  }
}
const json = (body) => ({ headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });

// POST .../items/{id}/dates { label_date, opened_on }, each a day "2026-12-31" or null
export const setDates = (id, dates) => change(`${id}/dates`, json(dates));
// POST .../items/{id}/check { result: "normal" | "changed" }
export const setCheck = (id, result) => change(`${id}/check`, json({ result }));

// POST .../items/{id}/photo, a JPEG. The backend compares it with the first one; that takes a few seconds.
export async function addPhoto(id, jpeg) {
  const r = await change(`${id}/photo`, { headers: { 'Content-Type': 'image/jpeg' }, body: jpeg });
  const message = { 413: 'The photo is too large.', 415: 'This photo format does not work.', 429: 'Enough photos for today. Try again tomorrow.',
    503: 'The AI could not compare the photo right now. Try again in a minute.' }[r.status];
  return message ? { ...r, message } : r;
}
export const photoUrl = (id, kind, takenAt) => `${itemsUrl()}/${id}/photo/${kind}?t=${encodeURIComponent(takenAt)}`;

// GET /boxes/{device_id}/history?limit=N[&before=received_at]
// Newest first. `before` = the full received_at of the oldest row already shown (next page).
// Always returns { kind: 'ok', data: { count, readings[] } } or an error; an empty page is ok.
let mockPage = 0;
export async function getHistory({ limit = 100, before = null } = {}) {
  const mock = mockName();
  let r;
  if (mock) {
    // Saved pages mock/history-<name>-p1.json, -p2.json, ...; a missing page = no more rows.
    mockPage = before ? mockPage + 1 : 1;
    r = await getJson(`mock/history-${mock}-p${mockPage}.json`);
  } else {
    const q = new URLSearchParams({ limit: String(limit) });
    if (before) q.set('before', before);
    r = await getJson(`${config.apiBase}/boxes/${encodeURIComponent(config.deviceId)}/history?${q}`);
  }
  if (r.kind === 'waiting') return { kind: 'ok', data: { count: 0, readings: [] } };
  if (r.kind === 'ok' && !Array.isArray(r.data.readings)) {
    return { kind: 'error', message: 'The server sent an unexpected answer.' };
  }
  return r;
}
