// App settings. Change these in one place only.
export const config = {
  // Where the backend REST API runs. '' = same address as this web app
  // (the backend will serve the app itself in the demo).
  apiBase: '',
  // The box shown in the app (device ID from the firmware: "p11-box-" + chip MAC).
  deviceId: 'p11-box-08A6F747F610',
  // How often the home screen asks for new data (the box sends every 30 min).
  refreshMs: 60_000,
  // Firmware warning limits (config/AppConfig.h), shown under the values.
  limits: { tempLowC: 0, tempHighC: 8, humLowRh: 20, humHighRh: 95 },
};

// Test mode: open the app with ?mock=ok (or gas-warning, offline-sensor-error,
// 404, real-esp32) to show a saved example response instead of the backend.
export function mockName() {
  const name = new URLSearchParams(window.location.search).get('mock');
  return name && /^[a-z0-9-]+$/.test(name) ? name : null;
}
