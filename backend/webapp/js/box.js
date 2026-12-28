// The picture of the box: floor with its reflection, glass, food and lid (rendered in Blender, img/night-*).
// Food and floor exist in three lights: dark, green-white (ok) and orange (warn). The lit picture lies
// over the dark one, so the lamp can fade, breathe and change its colour by opacity alone.
import { calm } from './motion.js';

const NS = 'http://www.w3.org/2000/svg';
const IMG = new URL('../img/night-', import.meta.url).href;
// Foods with a picture of their own, with their English and Turkish names (written without accents).
// The first match wins: "cherry tomato" is a tomato, "chicken eggs" are eggs, "tavuk eti" is chicken.
// Any other food shows the glass box with its name on a label.
const FOODS = Object.entries({
  tomato: 'tomato|domates', potato: 'potato|patates', onion: 'onion|sogan', garlic: 'garlic|sarimsak', carrot: 'carrot|havuc',
  cucumber: 'cucumber|salatalik|hiyar', zucchini: 'zucchini|courgette|kabak', pepper: 'pepper|biber', eggplant: 'eggplant|aubergine|patlican',
  broccoli: 'broccoli|brokoli', cauliflower: 'cauliflower|karnabahar', mushroom: 'mushroom|mantar', lettuce: 'lettuce|marul',
  cabbage: 'cabbage|lahana', corn: 'corn|sweetcorn|misir', bean: 'bean|fasulye',
  apple: 'apple|elma', orange: 'orange|mandarin|tangerine|portakal|mandalina', lemon: 'lemon|limon', banana: 'banana|muz', pear: 'pear|armut',
  peach: 'peach|nectarine|seftali|nektarin', apricot: 'apricot|kayisi', plum: 'plum|erik', strawberry: 'strawberry|strawberries|cilek',
  grape: 'grape|uzum', cherry: 'cherry|cherries|kiraz|visne', kiwi: 'kiwi|kivi', avocado: 'avocado|avokado', watermelon: 'watermelon|karpuz',
  pomegranate: 'pomegranate|nar', olive: 'olive|zeytin',
  egg: 'egg|yumurta', cheese: 'cheese|peynir|kasar|cheddar', bread: 'bread|ekmek', yogurt: 'yogurt|yoghurt', butter: 'butter|tereyagi',
  milk: 'milk|sut', fish: 'fish|balik|sea bass|levrek|cipura|hamsi', chicken: 'chicken|tavuk|pilic', meat: 'meat|beef|steak|et|biftek',
}).map(([picture, names]) => [picture, new RegExp(`\\b(${names})(s|es|ler|lar|i|u|si)?\\b`)]);
export const FOOD_PICTURES = FOODS.map(([picture]) => picture);
// These names hold a food word but look different.
const OTHER = /\b(sweet potato|tatli patates|spring onion|green onion|(taze|yesil) sogan|black pepper|(pul|kara) biber|olive oil|zeytin ?yagi|peanut butter|(kuru|dried|baked|kidney|black|coffee) (fasulye|beans?)|yer elmasi)/;

const plain = (text) => text.toLocaleLowerCase('tr').normalize('NFD').replace(/[\u0300-\u036f]/g, '').replaceAll('ı', 'i');

export function foodPicture(name) {
  const text = plain(name || '');
  if (OTHER.test(text)) return null;
  const hit = FOODS.find(([, words]) => words.test(text));
  return hit ? hit[0] : null;
}

const layer = (className, src) => {
  const img = Object.assign(document.createElement('img'), { className, alt: '', decoding: 'sync', draggable: false });
  if (src) img.src = `${IMG}${src}.webp`;
  return img;
};
const pause = (ms) => new Promise((done) => { setTimeout(done, ms); });

// Fills an empty <div class="box"> and returns { show, lamp, open }.
// show(name, { remember, open }): the item in the box or null; open = lift the lid and drop it in.
// lamp('ok' | 'warn' | 'off'): the light inside the box.
export function createBox(root) {
  const floor = layer('floor', 'plate-empty-dark'), floorLit = layer('floor lit');
  const back = layer('', 'glass'), food = layer('content'), foodLit = layer('content lit'), front = layer('front', 'glass');
  const glow = Object.assign(document.createElement('i'), { className: 'glow' });
  // Ring and halo are pictures of their own, so the halo can beat on the GPU.
  const [halo, ring] = ['light halo', 'light ring'].map((name) => {
    const svg = document.createElementNS(NS, 'svg');
    svg.setAttribute('viewBox', '0 0 940 640');
    svg.setAttribute('class', name);
    const e = document.createElementNS(NS, 'ellipse');
    for (const [k, v] of Object.entries({ cx: 503, cy: 52, rx: 65, ry: 16 })) e.setAttribute(k, v);
    svg.append(e);
    return svg;
  });
  const lid = Object.assign(document.createElement('div'), { className: 'lid' });
  lid.append(layer('', 'lid'), halo, ring);
  const label = Object.assign(document.createElement('span'), { className: 'label content' });
  root.setAttribute('aria-hidden', 'true');
  root.replaceChildren(floor, floorLit, back, glow, food, foodLit, front, label, lid);

  let shown;
  let state = 'off';
  let run = 0;                              // only the newest change may touch the screen

  const paint = () => {                     // the lit pictures for this food and this lamp colour
    const picture = foodPicture(shown);
    if (state === 'off') return;
    floorLit.src = `${IMG}plate-${picture || 'empty'}-${state}.webp`;
    if (picture) foodLit.src = `${IMG}${picture}-${state}.webp`;
  };
  const fill = (name) => {
    const picture = foodPicture(name);
    if (picture) food.src = `${IMG}${picture}-dark.webp`;
    food.hidden = foodLit.hidden = !picture;
    label.hidden = !name || picture !== null;
    label.textContent = name || '';
    paint();
  };

  async function show(name, { remember = true, open = false } = {}) {
    if (remember) sessionStorage.setItem('box-item', name || '');
    if (name === shown) return;
    const before = shown;
    shown = name;
    const thisRun = ++run;
    if (!open || calm()) { fill(name); return; }
    root.classList.remove('dropped');
    root.classList.add('opening');          // styles in css/scene.css
    if (before) root.classList.add('emptying');
    await pause(before ? 320 : 240);
    if (thisRun !== run) return;
    fill(name);
    if (!food.hidden) await Promise.all([food.decode(), foodLit.src ? foodLit.decode() : null]).catch(() => {});
    if (thisRun !== run) return;
    root.classList.remove('emptying');
    if (name) root.classList.add('dropped');
    await pause(name ? 480 : 60);
    if (thisRun !== run) return;
    root.classList.remove('opening', 'dropped');
  }

  // The lamp goes out, then comes on again in the new colour.
  let lampRun = 0;
  async function lamp(next) {
    if (next === state) return;
    const thisRun = ++lampRun;
    const wasOn = state !== 'off';
    state = next;
    root.classList.remove('on');
    if (next === 'off') return;
    if (wasOn && !calm()) await pause(380);
    if (thisRun !== lampRun) return;
    paint();
    await Promise.all([floorLit, foodLit].filter((x) => x.src && !x.hidden).map((x) => x.decode())).catch(() => {});
    if (thisRun === lampRun) root.classList.add('on');
  }

  show(sessionStorage.getItem('box-item') || null);     // the last known item, so the picture does not jump
  return { show, lamp, open: () => root.classList.add('opening') };
}
