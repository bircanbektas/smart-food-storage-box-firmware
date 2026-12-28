// Small helpers for motion. The styles are in css/motion.css.
export const calm = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;

// Plays a CSS animation class again, also when it is still on the element.
export function play(el, name) {
  el.classList.remove(name);
  void el.offsetWidth;                     // restart
  el.classList.add(name);
}

// Shows a new value at once; the text slides in only when it really changed.
// Numbers never count up: every number on the screen is a measured one.
export function swapText(el, text) {
  if (el.textContent === text) return false;
  el.textContent = text;
  if (!calm()) el.animate([{ opacity: 0, transform: 'translateY(6px)' }, { opacity: 1, transform: 'none' }], { duration: 240, easing: 'cubic-bezier(0.23, 1, 0.32, 1)' });
  return true;
}

// Rolls the changed characters of a measured value to the new ones, like a mechanical counter.
// It goes straight from the old to the new character: no made-up numbers in between.
export function roll(el, text) {
  const old = el.textContent;
  if (old === text) return;
  if (calm()) { el.textContent = text; return; }
  const way = parseFloat(text) < parseFloat(old) ? -1 : 1;      // falls when the value falls
  let moved = 0;
  el.replaceChildren(...[...text].map((char, i) => {
    const before = old[old.length - text.length + i] || '';     // compared from the right
    const slot = Object.assign(document.createElement('span'), { className: 'slot', textContent: char });
    if (before !== char) {
      slot.classList.add('moved');
      slot.dataset.old = before;
      slot.style.setProperty('--i', moved++);
      slot.style.setProperty('--way', way);
    }
    return slot;
  }));
}

// Shows a text word by word (at most about one second in total).
export function writeWords(el, text) {
  if (el.textContent === text) return;
  if (calm()) { el.textContent = text; return; }
  el.replaceChildren(...text.split(/(?<=\s)/).map((part, i) => {
    const word = Object.assign(document.createElement('span'), { className: 'word', textContent: part });
    word.style.setProperty('--i', Math.min(i, 24));
    return word;
  }));
}

// Folds a waiting card away when the first data arrives.
export async function foldAway(el) {
  if (el.hidden || calm()) { el.hidden = true; return; }
  await fold(el);
  el.hidden = true;
}

// Slides a list row out to the left, folds its place together and removes it.
export async function collapse(row) {
  if (!calm()) {
    await row.animate([{ transform: 'none', opacity: 1 }, { transform: 'translateX(-60%)', opacity: 0 }],
      { duration: 220, easing: 'cubic-bezier(0.77, 0, 0.175, 1)', fill: 'forwards' }).finished.catch(() => {});
    await fold(row);
  }
  row.remove();
}

async function fold(row) {
  row.classList.add('leaving');
  const style = getComputedStyle(row);
  await row.animate([
    { height: `${row.offsetHeight}px`, marginBottom: style.marginBottom, paddingTop: style.paddingTop, paddingBottom: style.paddingBottom },
    { height: '0px', opacity: 0, marginBottom: '0px', paddingTop: '0px', paddingBottom: '0px' },
  ], { duration: 260, easing: 'cubic-bezier(0.23, 1, 0.32, 1)' }).finished.catch(() => {});
  row.classList.remove('leaving');
}

// Runs the task now, then at every interval, but only while the screen is visible.
// Coming back to the app shows fresh data at once.
export function keepFresh(task, everyMs) {
  let timer = null;
  const start = () => { clearInterval(timer); task(); timer = setInterval(task, everyMs); };
  document.addEventListener('visibilitychange', () => { if (document.hidden) clearInterval(timer); else start(); });
  start();
}
