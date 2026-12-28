// The air around the box: fine drops in the lamp light, on a canvas. The light itself is css/scene.css.
// Light on phones: at most 36 dots, 30 frames per second, and it stops when nobody can see it.
import { config } from './config.js';
import { getLatest } from './api.js';
import { headline } from './format.js';
import { calm } from './motion.js';

const FRAME_MS = 1000 / 30;
const MAX_DROPS = 36;

// clear = upper part of the scene that stays free, so the drops never cross the text (0 to 1).
export function createAir(canvas, clear = 0.42) {
  const g = canvas.getContext('2d');
  let seed = 7;
  const random = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const drops = Array.from({ length: MAX_DROPS }, () => ({ x: random(), y: random(), r: 0.5 + random() * 1.3, speed: 0.4 + random(), phase: random() * 6 }));
  let now = { count: 0, live: false, rising: false };
  let visible = true, frame = 0, last = 0, clock = 0, w = 0, h = 0;

  function resize() {
    const scale = Math.min(window.devicePixelRatio || 1, 2);
    w = canvas.clientWidth; h = canvas.clientHeight;
    canvas.width = Math.round(w * scale); canvas.height = Math.round(h * scale);
    g.setTransform(scale, 0, 0, scale, 0, 0);
    draw();
  }

  function draw() {
    g.clearRect(0, 0, w, h);
    g.fillStyle = now.rising ? '#FFD2A6' : '#CFF5E6';
    for (const d of drops.slice(0, now.count)) {
      const way = now.rising ? -1 : 0.5;                       // warm air rises, cool drops sink
      const y = (((d.y + way * clock * 0.00004 * d.speed) % 1) + 1) % 1;
      g.globalAlpha = 0.6 * Math.min(1, y * 6, (1 - y) * 6);  // fades in and out at both ends
      g.beginPath();
      g.arc((d.x + Math.sin(clock * 0.0005 * d.speed + d.phase) * 0.012) * w, (clear + y * (1 - clear)) * h, d.r, 0, Math.PI * 2);
      g.fill();
    }
  }

  function loop(t) {
    frame = requestAnimationFrame(loop);
    if (t - last < FRAME_MS - 2) return;
    clock += Math.min(t - last, 100);
    last = t;
    draw();
  }

  function update() {
    cancelAnimationFrame(frame);
    if (now.live && visible && !document.hidden && !calm()) frame = requestAnimationFrame(loop); else draw();
  }

  new ResizeObserver(resize).observe(canvas);
  new IntersectionObserver(([e]) => { visible = e.isIntersecting; update(); }).observe(canvas);
  document.addEventListener('visibilitychange', update);
  // More humidity = more drops. No measured humidity = no drops.
  return ({ humidity, live, rising }) => {
    now = { count: Number.isFinite(humidity) ? Math.round((Math.min(100, Math.max(0, humidity)) / 100) * MAX_DROPS) : 0, live, rising };
    update();
  };
}

// State of the scene: ok, warn, wait or off. Light and air move only while the box is live.
export function setScene(scene, state, live) {
  scene.dataset.state = state;
  scene.classList.toggle('live', live);
}

// For screens that only show the box: its lamp in the colour of the latest reading.
export async function lightUp(scene, box) {
  const r = await getLatest();
  const state = r.kind === 'ok' ? headline(r.data, config.limits).state : r.kind === 'waiting' ? 'wait' : 'off';
  setScene(scene, state, r.kind === 'ok' && r.data.connection_status !== 'offline');
  box.lamp(state === 'ok' || state === 'warn' ? state : 'off');
}
