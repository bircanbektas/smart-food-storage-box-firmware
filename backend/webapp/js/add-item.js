// Add item. The box shows the food while its name is typed.
import { mockName } from './config.js';
import { addItem } from './api.js';
import { play } from './motion.js';
import { createBox } from './box.js';
import { lightUp } from './scene.js';

const $ = (id) => document.getElementById(id);

const box = createBox($('box'));
box.show(null, { remember: false });
lightUp(document.querySelector('.scene'), box);
// Opens only when the typing pauses, not at every letter.
let typing = 0;
$('name').addEventListener('input', () => {
  clearTimeout(typing);
  typing = setTimeout(() => box.show($('name').value.trim() || null, { remember: false, open: true }), 350);
});

$('form').addEventListener('submit', async (event) => {
  event.preventDefault();
  $('form-error').hidden = true;
  $('submit').classList.add('is-busy');
  $('submit').disabled = true;             // a double tap must not add the item twice
  const quantity = $('quantity').value === '' ? null : Number($('quantity').value);
  const dates = { label_date: $('label-date').value || null, opened_on: $('opened-on').value || null };
  const r = await addItem($('name').value.trim(), quantity, dates);
  if (r.kind === 'ok') {
    $('submit').classList.remove('is-busy');
    $('submit').classList.add('is-done');
    $('submit').innerHTML = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="3" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M5 12.5 10 17.5 19 7"/></svg>Added';
    sessionStorage.setItem('box-item', $('name').value.trim());   // the box on the next screen already holds it
    setTimeout(() => location.replace(`items.html${location.search}`), 450);
    return;
  }
  $('form-error').textContent = r.message || 'The item could not be added.';
  $('form-error').hidden = false;
  play($('form-error'), 'shake');
  $('submit').classList.remove('is-busy');
  $('submit').disabled = false;
});

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += location.search;
