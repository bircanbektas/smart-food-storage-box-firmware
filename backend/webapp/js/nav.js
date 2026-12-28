// Runs before the first paint. Tells the styles which way the app moves between two screens:
// to a deeper screen or a tab further right = "forward", the other way = "back".
(() => {
  const TAB = { items: 1, 'add-item': 1, storage: 1, item: 1, config: 2 };
  const DEEP = ['history', 'alerts', 'add-item', 'storage', 'item'];
  const root = document.documentElement;
  const place = (url) => {
    const name = new URL(url).pathname.split('/').pop().replace('.html', '');
    return { tab: TAB[name] || 0, depth: DEEP.includes(name) ? 1 : 0 };
  };
  // Opened directly: the cards come in one after another. Between screens only the screen moves.
  if (!('onpagereveal' in window)) { root.classList.add('enter'); return; }
  window.addEventListener('pagereveal', (event) => {
    // A skipped transition (fast tapping, hidden tab) is not an error: the page is simply shown.
    const t = event.viewTransition;
    if (t) for (const p of [t.ready, t.finished, t.updateCallbackDone]) p.catch(() => {});
    const activation = window.navigation && window.navigation.activation;
    const from = (activation && activation.from && activation.from.url) || document.referrer;
    if (!t || !from || !from.startsWith(location.origin)) { root.classList.add('enter'); return; }
    const a = place(from), b = place(location.href);
    const step = (b.tab - a.tab) || (b.depth - a.depth);
    if (step === 0) return;
    root.dataset.nav = `${step > 0 ? 'forward' : 'back'}${a.tab === b.tab ? ' push' : ' tab'}`;
    t.finished.catch(() => {}).then(() => { delete root.dataset.nav; });
  });
})();
