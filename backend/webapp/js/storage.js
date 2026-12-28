// Storage History: removed items, last removed first.
import { mockName } from './config.js';
import { getRemovedItems } from './api.js';
import { daysAgo, itemText } from './format.js';

const $ = (id) => document.getElementById(id);
const el = (tag, className, textContent) => Object.assign(document.createElement(tag), { className, textContent });

async function main() {
  const r = await getRemovedItems();
  if (r.kind !== 'ok') {
    $('error').hidden = false;
    $('error-text').textContent = r.message || 'The storage history could not be loaded.';
    return;
  }
  $('empty').hidden = r.data.items.length > 0;
  if (r.data.items.length === 0) $('say').textContent = 'Nothing removed yet.';
  $('items').replaceChildren(...r.data.items.map((item, i) => {
    const li = el('li', 'row item rise', '');
    li.style.setProperty('--i', Math.min(i, 5));
    const text = el('div', '', '');
    text.append(el('b', '', itemText(item)),
      el('p', 'note', `Removed ${daysAgo(item.removed_at)} • Added ${daysAgo(item.added_at)}`));
    li.append(text);
    return li;
  }));
}

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
main();
