// Small line chart drawn as SVG (no library). Oldest reading on the left.
// Missing values (null) leave a gap in the line; they are never drawn as 0.
const NS = 'http://www.w3.org/2000/svg';

function el(name, attrs, text) {
  const e = document.createElementNS(NS, name);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, String(v));
  if (text !== undefined) e.textContent = text;
  return e;
}

// points: [{ t: time in ms, v: number | null, alert: bool, label: '15:31' }]
// opts: { digits, limits: [low, high], unit, color, height, tick: (ms) => time label or null (no time axis),
//         from, to: time range shared by several charts, values: false = no numbers at the lines (gas is relative),
//         reveal: draw the line from left to right, live: the newest reading sends out a ring }
// The colour runs over the full width; texts keep a margin of PAD.
export function drawChart(svg, points, opts) {
  const W = opts.width || 390, H = opts.height || 130, PAD = 22, T = 12, B = opts.tick ? 24 : 4;
  svg.markTime = () => {};
  svg.setAttribute('viewBox', `0 0 ${W} ${H}`);
  svg.replaceChildren();
  const pts = points.filter((p) => Number.isFinite(p.t)).sort((a, b) => a.t - b.t);
  const vals = pts.filter((p) => Number.isFinite(p.v)).map((p) => p.v);
  if (vals.length === 0) {
    svg.append(el('text', { x: W / 2, y: H / 2, 'text-anchor': 'middle', class: 'ch-empty' }, 'No values'));
    return;
  }
  let lo = Math.min(...vals), hi = Math.max(...vals);
  // Show a limit line only when it is near the data (otherwise the line would flatten).
  const span0 = Math.max(hi - lo, 1);
  const limits = (opts.limits || []).filter((x) => x >= lo - span0 && x <= hi + span0);
  for (const x of limits) { lo = Math.min(lo, x); hi = Math.max(hi, x); }
  const pad = Math.max((hi - lo) * 0.15, 0.5);
  lo -= pad; hi += pad;
  const t0 = opts.from || pts[0].t, t1 = opts.to || pts[pts.length - 1].t;
  const X = (t) => (t1 === t0 ? W / 2 : ((t - t0) / (t1 - t0)) * (W - PAD));   // the newest value stays clear of the edge
  const Y = (v) => T + (1 - (v - lo) / (hi - lo)) * (H - T - B);

  // Light band: the part of the chart that is inside the limits.
  if (opts.limits && opts.limits.length === 2) {
    const top = Y(Math.min(hi, Math.max(lo, opts.limits[1]))), bottom = Y(Math.max(lo, Math.min(hi, opts.limits[0])));
    if (bottom > top) svg.append(el('rect', { x: 0, y: top, width: W, height: bottom - top, class: 'ch-band' }));
  }

  const plot = svg.appendChild(el('g', opts.reveal ? { class: 'ch-reveal' } : {}));
  // The colour fades out below the line.
  const fade = el('linearGradient', { id: `${svg.id}-fade`, x1: 0, x2: 0, y1: 0, y2: 1 });
  fade.append(el('stop', { offset: 0, 'stop-opacity': 0.45, style: `stop-color:${opts.color}` }), el('stop', { offset: 1, 'stop-opacity': 0, style: `stop-color:${opts.color}` }));
  plot.append(fade);
  // Line segments, broken at every missing value.
  let seg = [];
  const flush = () => {
    if (seg.length > 1) {
      const x = (point) => point.split(',')[0];
      plot.append(el('polygon', { points: `${x(seg[0])},${H - B} ${seg.join(' ')} ${x(seg[seg.length - 1])},${H - B}`, fill: `url(#${svg.id}-fade)` }));
      plot.append(el('polyline', { points: seg.join(' '), class: 'ch-line', style: `stroke:${opts.color}` }));
    }
    seg = [];
  };
  for (const p of pts) {
    if (Number.isFinite(p.v)) seg.push(`${X(p.t).toFixed(1)},${Y(p.v).toFixed(1)}`);
    else flush();
  }
  flush();
  // Dots: warning readings are marked. With many readings only warnings, the newest one and
  // readings without a neighbour (no line) keep their dot.
  const has = (i) => pts[i] !== undefined && Number.isFinite(pts[i].v);
  for (const [i, p] of pts.entries()) {
    if (!has(i)) continue;
    if (vals.length > 30 && !p.alert && i !== pts.length - 1 && (has(i - 1) || has(i + 1))) continue;
    plot.append(el('circle', { cx: X(p.t), cy: Y(p.v), r: p.alert ? 4 : 2.5, class: p.alert ? 'ch-dot alert' : 'ch-dot', style: `fill:${opts.color}` }));
  }

  // Texts lie over the colour: limits, highest and lowest value, times.
  const text = (x, y, words, anchor = 'start') => svg.append(el('text', { x, y, 'text-anchor': anchor, class: 'ch-axis' }, words));
  for (const x of limits) text(PAD, Y(x) + (x === opts.limits[0] ? -5 : 13), `limit ${x}${opts.unit || ''}`);
  if (opts.values !== false) {
    const max = Math.max(...vals), min = Math.min(...vals);
    const high = pts.find((p) => p.v === max), low = pts.find((p) => p.v === min);
    const place = (p) => Math.min(W - PAD - 14, Math.max(PAD + 14, X(p.t)));
    text(place(high), Math.max(10, Y(max) - 8), max.toFixed(opts.digits), 'middle');
    if (max - min > span0 * 0.2 && high !== low) text(place(low), Math.min(H - B - 3, Y(min) + 16), min.toFixed(opts.digits), 'middle');
  }
  if (opts.tick) {
    text(PAD, H - 7, opts.tick(t0));
    if (t1 > t0) {
      const middle = opts.tick((t0 + t1) / 2);
      if (middle !== opts.tick(t0) && middle !== opts.tick(t1)) text(W / 2, H - 7, middle, 'middle');
      text(W - PAD, H - 7, opts.tick(t1), 'end');
    }
  }

  // Marks the reading chosen in any of the charts: a line at its time and a larger dot on its value.
  const newest = pts[pts.length - 1];
  if (opts.live && Number.isFinite(newest.v)) plot.append(el('circle', { cx: X(newest.t), cy: Y(newest.v), r: 5, class: 'ch-now', style: `fill:${opts.color}` }));
  // Both glide from reading to reading.
  const line = el('line', { x1: 0, x2: 0, y1: T, y2: H - B, class: 'ch-cursor', visibility: 'hidden' });
  const dot = el('circle', { cx: 0, cy: 0, r: 6.5, class: 'ch-pick', style: `fill:${opts.color}`, visibility: 'hidden' });
  svg.append(line, dot);
  svg.markTime = (t) => {
    const p = pts.find((x) => x.t === t);
    line.setAttribute('visibility', p ? 'visible' : 'hidden');
    dot.setAttribute('visibility', p && Number.isFinite(p.v) ? 'visible' : 'hidden');
    if (!p) return;
    line.style.transform = `translateX(${X(t)}px)`;
    if (Number.isFinite(p.v)) dot.style.transform = `translate(${X(t)}px, ${Y(p.v)}px)`;
  };

  // Tap / hover: report the time of the nearest reading (the page shows all values for it).
  const pick = (ev) => {
    const box = svg.getBoundingClientRect();
    const x = ((ev.clientX - box.left) / box.width) * W;
    let best = null;
    for (const p of pts) if (!best || Math.abs(X(p.t) - x) < Math.abs(X(best.t) - x)) best = p;
    if (best && opts.onPick) opts.onPick(best.t);
  };
  svg.onpointermove = pick;
  svg.onpointerdown = pick;
}
