// Alert preferences from the Config screen, saved on this phone only (localStorage).
// They only hide alert cards in the app; the box always measures and warns.
const KEY = 'p11-alert-prefs';

export function loadPrefs() {
  try { return JSON.parse(localStorage.getItem(KEY)) || {}; } catch { return {}; }
}

export function savePrefs(prefs) {
  try { localStorage.setItem(KEY, JSON.stringify(prefs)); } catch { /* private mode: not saved */ }
}
