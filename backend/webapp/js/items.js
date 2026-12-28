// Items: what is in the box, newest first.
import { config, mockName } from './config.js';
import { getConditions, getFreshness, getItems, removeItem } from './api.js';
import { conditionsView, countText, daysAgo, freshnessView, itemText } from './format.js';
import { collapse, keepFresh, swapText } from './motion.js';
import { createBox } from './box.js';
import { lightUp } from './scene.js';

const $ = (id) => document.getElementById(id);
const box = createBox($('box'));
const el = (tag, className, textContent) => Object.assign(document.createElement(tag), { className, textContent });

function showError(message) {
  $('error').hidden = !message;
  $('error-text').textContent = message || '';
}

// Resolves to true when "Remove" was chosen; Cancel, Esc and a tap next to the sheet keep the item.
function confirmRemove(item) {
  const sheet = $('remove-sheet');
  $('remove-title').textContent = `Remove ${itemText(item)} from the box?`;
  sheet.returnValue = '';
  sheet.showModal();
  return new Promise((resolve) => {
    sheet.addEventListener('close', () => resolve(sheet.returnValue === 'remove'), { once: true });
  });
}
$('remove-sheet').addEventListener('click', (event) => { if (event.target === event.currentTarget) event.currentTarget.close(); });

// "500 g, added today"
const added = (item) => `${Number.isFinite(item.quantity_g) ? `${item.quantity_g} g, added` : 'Added'} ${daysAgo(item.added_at)}`;

function wireRemove(button, item, row) {
  button.setAttribute('aria-label', `Remove ${item.name}`);
  button.onclick = async () => {
    if (!await confirmRemove(item)) return;
    button.disabled = true;
    button.classList.add('is-busy');
    const r = await removeItem(item.id);
    button.disabled = false;
    button.classList.remove('is-busy');
    if (r.kind === 'error') { showError(r.message); return; }
    if (row) await collapse(row);
    load();                                // also after 404: the item is already gone
  };
}

// The newest item is the active one: it is shown in the box, and the AI advice is about it.
function renderActive(item) {
  $('active').hidden = false;
  box.show(item ? item.name : null, { open: !firstLoad });
  $('active-name').textContent = item ? item.name : '';
  $('active-note').textContent = item ? added(item) : '';
  document.querySelector('.food .head').hidden = !item;
  $('advice-note').hidden = !item;
  if (item) wireRemove($('active-remove'), item);
}

function row(item, index) {
  const li = el('li', 'row item', '');
  const text = Object.assign(el('a', '', ''), { href: itemLink(item) });
  text.append(el('b', '', item.name), el('p', 'note', added(item)));
  const state = el('p', 'note state', '');
  state.dataset.item = item.id;
  text.append(state);
  const button = el('button', 'pill', 'Remove');
  button.type = 'button';
  wireRemove(button, item, li);
  li.append(text, button);
  if (firstLoad) { li.classList.add('rise'); li.style.setProperty('--i', Math.min(index, 5)); }
  return li;
}

// How the active item has been stored since it was added. Without an answer the panel stays away.
async function renderConditions() {
  const v = conditionsView(await getConditions());
  $('conditions').hidden = !v;
  if (!v) return;
  $('conditions').classList.toggle('alert', v.tone === 'warn');
  swapText($('conditions-word'), v.word);
  $('conditions-reason').textContent = v.reason;
  $('conditions-bar').style.setProperty('--part', v.part);
}

const itemLink = (item) => `item.html?${new URLSearchParams({ id: item.id, ...(mockName() && { mock: mockName() }) })}`;

// The estimate of every item: a panel for the active one, a line for the others.
async function renderFreshness() {
  const r = await getFreshness();
  if (r.kind !== 'ok') return;
  const [active, ...others] = r.data.items;
  $('freshness').hidden = !active;
  if (active) {
    const v = freshnessView(active);
    $('freshness').href = itemLink(active.item);
    $('freshness').className = `gauge ${v.tone === 'warn' ? 'alert' : v.tone}${v.now ? ' now' : ''}`;
    $('freshness').style.setProperty('--mark', v.mark);
    swapText($('freshness-word'), v.word);
    $('freshness-reason').textContent = active.reasons[0];
    requestAnimationFrame(() => $('freshness').style.setProperty('--part', v.part));    // the bar grows from empty
  }
  for (const f of others) {
    const line = document.querySelector(`.state[data-item="${f.item.id}"]`), v = freshnessView(f);
    if (line) { line.className = `note state ${v.tone}`; line.textContent = `${v.word} • ${f.reasons[0]}`; }
  }
}

let firstLoad = true;
async function load() {
  const r = await getItems();
  if (r.kind !== 'ok') { showError(r.message || 'The items could not be loaded.'); return; }
  showError(null);
  const [active, ...others] = r.data.items;
  $('say').textContent = active ? `${countText(r.data.items.length)} in the box.` : 'The box is empty.';
  renderActive(active || null);
  renderConditions();
  $('items').replaceChildren(...others.map(row));
  renderFreshness();
  firstLoad = false;
}

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
load();
keepFresh(renderConditions, config.refreshMs);
lightUp($('active'), box);
