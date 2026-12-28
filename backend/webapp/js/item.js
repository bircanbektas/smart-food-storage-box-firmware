// One item: its freshness estimate, the own check, the photo comparison and the dates.
import { mockName } from './config.js';
import { addPhoto, getFreshness, photoUrl, setCheck, setDates } from './api.js';
import { daysAgo, freshnessView, itemText } from './format.js';
import { play, swapText, writeWords } from './motion.js';

const $ = (id) => document.getElementById(id);
const id = Number(new URLSearchParams(location.search).get('id'));
const PHOTO_SIDE = 1024;        // pixels; enough to see spots, about 200 kB
let shownPhoto = null;          // time of the latest photo on the screen

function showError(message) {
  $('error').hidden = !message;
  $('error-text').textContent = message || '';
  if (message) $('error').scrollIntoView({ block: 'nearest', behavior: 'smooth' });
}

function renderEstimate(f) {
  const v = freshnessView(f);
  $('estimate').className = `gauge card ${v.tone === 'warn' ? 'alert' : v.tone}${v.now ? ' now' : ''}`;
  $('estimate').style.setProperty('--mark', v.mark);
  requestAnimationFrame(() => $('estimate').style.setProperty('--part', v.part));       // the bar grows from empty
  swapText($('word'), v.word);
  $('track-text').textContent = f.track ? f.track.text : 'No date yet';
  $('reasons').replaceChildren(...f.reasons.map((reason, i) => {
    const li = Object.assign(document.createElement('li'), { className: 'rise', textContent: reason });
    li.style.setProperty('--i', i);
    return li;
  }));
  $('source').hidden = !f.source;
  if (f.source) { $('source-link').textContent = f.source; $('source-link').href = f.source_url; }
}

function renderCheck(f) {
  for (const result of ['normal', 'changed']) $(result).setAttribute('aria-pressed', f.check === result);
  $('checked').textContent = f.check ? `Your last check: ${daysAgo(f.checked_at)}.` : 'Your answer is part of the estimate.';
}

function renderPhotos(f) {
  const { first_photo: first, latest_photo: latest } = f;
  $('photos').hidden = !first;
  $('take-text').textContent = first ? 'Take a new photo' : 'Take the first photo';
  if (!first) { $('photo-text').textContent = 'Later photos are compared with the first one, so you can see what changed.'; return; }
  $('photo-first').src = photoUrl(id, 'first', first.taken_at);
  $('tag-first').textContent = `First, ${daysAgo(first.taken_at)}`;
  for (const part of [$('photo-latest'), $('cut'), $('tag-latest'), document.querySelector('.handle')]) part.hidden = !latest;
  $('photo-text').classList.toggle('warn', Boolean(latest) && ['possible', 'clear'].includes(latest.change));
  if (!latest) { $('photo-text').textContent = 'Saved. Take the next one tomorrow in the same light.'; return; }
  $('tag-latest').textContent = `Now, ${daysAgo(latest.taken_at)}`;
  if (latest.taken_at !== shownPhoto) {
    $('photo-latest').src = photoUrl(id, 'latest', latest.taken_at);
    $('photo-latest').decode().catch(() => {}).then(() => play($('photos'), 'reveal'));
    shownPhoto = latest.taken_at;
  }
  writeWords($('photo-text'), latest.description);
}

async function load() {
  const r = await getFreshness();
  if (r.kind !== 'ok') { showError(r.message || 'The item could not be loaded.'); return; }
  const f = r.data.items.find((row) => row.item.id === id);
  if (!f) { $('say').textContent = 'This item is not in the box any more.'; $('content').hidden = true; return; }
  $('say').textContent = itemText(f.item);
  $('added').textContent = `Added ${daysAgo(f.item.added_at)}`;
  $('label-date').value = f.item.label_date || '';
  $('opened-on').value = f.item.opened_on || '';
  $('disclaimer').textContent = r.data.disclaimer;
  renderEstimate(f);
  renderCheck(f);
  renderPhotos(f);
  $('content').hidden = false;
}

// Sends a change, then shows the new estimate. Returns true when it worked.
async function send(task) {
  showError(null);
  const r = await task;
  if (r.kind === 'ok') await load(); else showError(r.message || 'That did not work. Try again.');
  return r.kind === 'ok';
}

for (const result of ['normal', 'changed']) $(result).addEventListener('click', () => send(setCheck(id, result)));

$('dates').addEventListener('submit', async (event) => {
  event.preventDefault();
  $('save').classList.add('is-busy');
  const ok = await send(setDates(id, { label_date: $('label-date').value || null, opened_on: $('opened-on').value || null }));
  $('save').classList.remove('is-busy');
  if (ok) $('estimate').scrollIntoView({ block: 'center', behavior: 'smooth' });
});

$('cut').addEventListener('input', () => $('photos').style.setProperty('--cut', $('cut').value / 100));

// Smaller, upright and without the place where it was taken: the canvas keeps only the pixels.
async function toJpeg(file) {
  const picture = await createImageBitmap(file, { imageOrientation: 'from-image' });
  const scale = Math.min(1, PHOTO_SIDE / Math.max(picture.width, picture.height));
  const canvas = Object.assign(document.createElement('canvas'), { width: Math.round(picture.width * scale), height: Math.round(picture.height * scale) });
  canvas.getContext('2d').drawImage(picture, 0, 0, canvas.width, canvas.height);
  picture.close();
  return new Promise((resolve, reject) => { canvas.toBlob((blob) => (blob ? resolve(blob) : reject(new Error('no picture'))), 'image/jpeg', 0.82); });
}

$('file').addEventListener('change', async () => {
  const [file] = $('file').files;
  $('file').value = '';                    // the same photo can be chosen again
  if (!file) return;
  let jpeg;
  try { jpeg = await toJpeg(file); } catch { showError('This photo could not be read. Try another one.'); return; }
  const comparing = !$('photos').hidden;
  const preview = URL.createObjectURL(jpeg);
  $(comparing ? 'photo-latest' : 'photo-first').src = preview;
  $('photo-latest').hidden = !comparing;
  $('photos').hidden = false;
  $('photos').classList.add('scanning');
  $('photo-text').classList.remove('warn');
  $('photo-text').textContent = comparing ? 'Comparing with the first photo…' : 'Saving…';
  $('file').disabled = true;
  $('take').classList.add('is-busy');
  const ok = await send(addPhoto(id, jpeg));
  $('photos').classList.remove('scanning');
  $('take').classList.remove('is-busy');
  $('file').disabled = false;
  if (!ok) { shownPhoto = null; await load(); }       // back to the photos the server has
  URL.revokeObjectURL(preview);
});

$('mock-note').hidden = mockName() === null;
if (mockName()) for (const a of document.querySelectorAll('a[href$=".html"]')) a.href += `?mock=${mockName()}`;
load();
