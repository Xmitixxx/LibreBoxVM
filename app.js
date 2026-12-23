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
  $('cmd').textContent = `libreboxvm modifyvm TestVM --x86-cpu-brand "${name}"`;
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

// Show the newest GitHub release. If GitHub cannot be reached, the links in index.html stay.
// Every release is a pre-release, so /releases/latest would not find them.
const repo = 'https://github.com/Xmitixxx/LibreBoxVM/releases/';
// Windows releases before alpha.16 are ZIP archives.
const files = { linux: /linux.*\.tar\.gz$/i, windows: /(setup.*\.exe|windows.*\.zip)$/i };
fetch('https://api.github.com/repos/Xmitixxx/LibreBoxVM/releases?per_page=15')
  .then(r => { if (!r.ok) throw r.status; return r.json(); })
  .then(all => {
    const list = all.filter(r => !r.draft).sort((a, b) => b.published_at.localeCompare(a.published_at));
    const version = r => r.tag_name.replace(/^v/, '');
    const asset = (r, re) => r.assets.find(a => a.state === 'uploaded' && re.test(a.name) && a.browser_download_url.startsWith(repo + 'download/'));
    const newest = list.find(r => Object.values(files).some(re => asset(r, re)));
    if (!newest) return;
    $('ver').textContent = version(newest);
    $('notes').href = repo + 'tag/' + encodeURIComponent(newest.tag_name);
    for (const [id, re] of Object.entries(files)) {
      const from = list.find(r => asset(r, re));
      if (!from) continue;
      const a = asset(from, re);
      const ext = a.name.match(/(\.tar)?\.\w+$/)[0];
      $(id).href = a.browser_download_url;
      $(id).textContent = `Download ${from === newest ? '' : version(from) + ' '}${ext} (${Math.round(a.size / 1e6)} MB)`;
    }
  })
  .catch(() => {});
}
