{
const $ = id => document.getElementById(id);
const tabs = document.querySelectorAll('.tabs button');
tabs.forEach(b => b.onclick = () => {
  tabs.forEach(t => t.setAttribute('aria-pressed', t === b));
  $('screen').src = b.dataset.i + '.webp';
  $('screen').alt = b.dataset.a;
});

let cpus = [], chosen = 'IBM Espresso (Nintendo Wii U)';
const button = name => {
  const b = document.createElement('button');
  b.type = 'button'; b.textContent = name; b.onclick = () => pick(name);
  return b;
};
function pick(name) {
  chosen = name;
  $('name').textContent = name;
  $('cmd').textContent = `./vbox modifyvm TestVM --x86-cpu-brand "${name}"`;
  $('copy').textContent = 'Copy command';
  document.querySelectorAll('#hits button').forEach(b => b.setAttribute('aria-pressed', b.textContent === name));
}
function search() {
  const words = $('q').value.toLowerCase().split(/\s+/).filter(Boolean);
  const found = cpus.filter(c => words.every(w => c.toLowerCase().includes(w)));
  $('hits').replaceChildren(...found.slice(0, 60).map(c => {
    const li = document.createElement('li'), b = button(c);
    b.setAttribute('aria-pressed', c === chosen); li.append(b); return li;
  }));
  $('hits').scrollTop = 0;
  $('count').textContent = !found.length ? 'No match. You can still type any name of up to 48 ASCII characters in LibreBoxVM.'
    : found.length > 60 ? `Showing 60 of ${found.length.toLocaleString('en')} processors` : `${found.length} found`;
}
document.querySelector('.quick').append(...['IBM Espresso (Nintendo Wii U)', 'IBM Cell Broadband Engine (PS3)', 'AMD Ryzen 9 9950X3D', 'Intel Core i9-14900K'].map(button));
$('q').oninput = search;
fetch('cpus.json').then(r => { if (!r.ok) throw r.status; return r.json(); })
  .then(d => { cpus = d; search(); })
  .catch(() => { $('count').textContent = 'The catalog could not load. Reload the page to try again.'; });
$('copy').onclick = async () => {
  try { await navigator.clipboard.writeText($('cmd').textContent); $('copy').textContent = 'Copied'; }
  catch { getSelection().selectAllChildren($('cmd')); $('copy').textContent = 'Selected: press Ctrl+C'; }
};
}
