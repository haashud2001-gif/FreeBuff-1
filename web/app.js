'use strict';

/* ---------- tiny helpers ---------- */
const $ = (sel, root) => (root || document).querySelector(sel);
const main = $('#main');

const esc = (s) => String(s == null ? '' : s).replace(/[&<>"']/g, (c) => (
  { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]
));

async function api(path) {
  const res = await fetch(path, { headers: { Accept: 'application/json' } });
  if (!res.ok) throw new Error('Request failed: ' + res.status);
  return res.json();
}

function toast(text) {
  const el = $('#toast');
  el.textContent = text;
  el.hidden = false;
  clearTimeout(el._t);
  el._t = setTimeout(() => { el.hidden = true; }, 2200);
}

function debounce(fn, ms) {
  let t;
  return (...args) => { clearTimeout(t); t = setTimeout(() => fn(...args), ms); };
}

const state = { tree: null, stats: null, activeCat: null };

/* ---------- sidebar ---------- */
function renderNav() {
  if (!state.tree) return;
  const nav = $('#nav');
  nav.innerHTML = '';
  state.tree.categories.forEach((cat) => {
    const wrap = document.createElement('div');
    wrap.className = 'cat';
    if (cat.name !== state.activeCat) wrap.classList.add('collapsed');
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.innerHTML = '<span>' + esc(cat.label) + '</span><span class="count">' + cat.count + '</span>';
    btn.addEventListener('click', () => wrap.classList.toggle('collapsed'));
    const ul = document.createElement('ul');
    cat.pages.forEach((p) => {
      const li = document.createElement('li');
      const a = document.createElement('a');
      a.href = '#/p/' + p.id.split('/').map(encodeURIComponent).join('/');
      a.textContent = p.title;
      a.dataset.id = p.id;
      li.appendChild(a);
      ul.appendChild(li);
    });
    wrap.appendChild(btn);
    wrap.appendChild(ul);
    nav.appendChild(wrap);
  });
  highlightActive();
}

function highlightActive() {
  const hash = location.hash.replace(/^#\/p\//, '');
  const current = decodeURIComponent(hash);
  document.querySelectorAll('#nav a').forEach((a) => {
    a.classList.toggle('active', a.dataset.id === current);
  });
}

function renderStatus() {
  if (!state.stats) return;
  $('#status').innerHTML =
    '<div>' + state.stats.pages + ' pages · ' + state.stats.words.toLocaleString() + ' words</div>' +
    '<div>Offline. No network, no accounts.</div>' +
    '<div style="margin-top:10px"><button class="chip" id="reloadBtn" type="button">Reload content from disk</button></div>';
  const btn = $('#reloadBtn');
  if (btn) {
    btn.addEventListener('click', async () => {
      try {
        await fetch('/api/reload', { method: 'POST' });
        state.tree = await api('/api/tree');
        state.stats = state.tree.stats;
        renderNav();
        renderStatus();
        toast('Content reloaded');
      } catch (e) { toast('Reload failed'); }
    });
  }
}

/* ---------- home ---------- */
const QUICK = [
  ['medical/triage', 'Triage: who first', 'Sort casualties in the first five minutes'],
  ['medical/bleeding', 'Stop severe bleeding', 'Pressure, packing, tourniquet'],
  ['medical/cpr', 'CPR and choking', 'Adults, children, infants'],
  ['water/purification', 'Make water safe', 'Boil, filter, disinfect'],
  ['foraging/by-state', 'Foraging by state', 'Every state and every region'],
  ['hunting/hunting-basics', 'Hunt, trap and fish', 'Meat, snares, set lines and safe cooking'],
  ['shelter/shelter-basics', 'Shelter and fire', 'Stay dry, warm and alive tonight'],
  ['crafting/soap', 'Make soap from fat and ash', 'Recipes for soap, candles, glue and more'],
  ['radio/emergency-frequencies', 'Radio frequencies', 'Weather, CB, FRS, GMRS and ham'],
];

async function showHome() {
  state.activeCat = null;
  renderNav();
  const tree = state.tree ? state.tree.categories : [];
  const cards = tree.map((cat) => `
    <div class="card">
      <h3>${esc(cat.label)}</h3>
      <p>${cat.count} guides</p>
      <a class="more" href="#/p/${encodeURIComponent(cat.pages[0] ? cat.pages[0].id : '')}">Start here →</a>
    </div>`).join('');
  const quick = QUICK.map(([id, title, sub]) =>
    `<a href="#/p/${id}"><b>${esc(title)}</b><span>${esc(sub)}</span></a>`).join('');
  main.innerHTML = `
    <div class="hero">
      <h1>Doomsday Wiki</h1>
      <p>An offline library for hard times: first aid, water, food, gardening, livestock, foraging
      for every state, hunting and fishing, shelter, craft recipes, radio frequencies, and energy and
      repair. It runs from a USB stick with no internet. Print the pages you need and keep them dry.</p>
    </div>
    <div class="section-title">If someone is hurt now</div>
    <div class="quick">${quick}</div>
    <div class="section-title">Browse the library</div>
    <div class="cards">${cards}</div>
    <div class="section-title">How to use this</div>
    <article>
      <p>Type in the search box at the top. Search is full text and works offline. Every page is a
      plain text file in the <code>content</code> folder, so you can edit it in any text editor.
      Restart the program to load your changes, or use <b>Reload content from disk</b> at the bottom
      of the menu.</p>
      <p>This wiki does not replace a doctor, a vet or a local expert. Read the safety notes on each
      page before you act.</p>
    </article>`;
}

/* ---------- page view ---------- */
async function showPage(id) {
  main.innerHTML = '<p class="empty">Loading…</p>';
  let page;
  try {
    page = await api('/api/page?id=' + encodeURIComponent(id));
  } catch (e) {
    main.innerHTML = '<div class="empty">Page not found. <a href="#/">Go home</a>.</div>';
    return;
  }
  state.activeCat = page.category;
  renderNav();
  highlightActive();
  const tags = (page.tags || []).map((t) => `<span class="tag">${esc(t)}</span>`).join('');
  const pager = `
    <div class="pager">
      ${page.prev ? `<a href="#/p/${encodeURIComponent(page.prev.id)}"><small>Previous</small>${esc(page.prev.title)}</a>` : '<span></span>'}
      ${page.next ? `<a class="next" href="#/p/${encodeURIComponent(page.next.id)}"><small>Next</small>${esc(page.next.title)}</a>` : ''}
    </div>`;
  main.innerHTML = `
    <div class="crumbs">${esc(page.categoryLabel)} <span>/</span> ${esc(page.title)}</div>
    <article>${page.html}</article>
    <div class="tags">${tags}</div>
    ${pager}
    <div class="filehint">Source: ${esc(page.file)} · last loaded from disk. Edit it in any text editor.</div>`;

  // Keep internal links in the app; they are hash links, so the router handles them.
  document.title = page.title + ' · Doomsday Wiki';
  window.scrollTo({ top: 0 });
}

/* ---------- search ---------- */
async function showSearch(query, category) {
  state.activeCat = null;
  renderNav();
  const cats = state.tree ? state.tree.categories : [];
  const chips = [`<button class="chip ${category ? '' : 'on'}" data-cat="">All sections</button>`]
    .concat(cats.map((c) => `<button class="chip ${category === c.name ? 'on' : ''}" data-cat="${esc(c.name)}">${esc(c.label)}</button>`))
    .join('');
  main.innerHTML = `
    <h1 style="font-family:var(--serif);font-size:28px;margin:0 0 4px">Search</h1>
    <p class="empty" style="padding:0 0 10px">Results for “${esc(query)}”</p>
    <div class="filters" id="filters">${chips}</div>
    <div class="results" id="results"><p class="empty">Searching…</p></div>`;
  $('#filters').addEventListener('click', (ev) => {
    const btn = ev.target.closest('.chip');
    if (!btn) return;
    const cat = btn.dataset.cat || '';
    location.hash = '#/search/' + encodeURIComponent(query) + (cat ? '?cat=' + encodeURIComponent(cat) : '');
  });
  let data;
  try {
    data = await api('/api/search?q=' + encodeURIComponent(query) + (category ? '&category=' + encodeURIComponent(category) : ''));
  } catch (e) {
    $('#results').innerHTML = '<p class="empty">Search failed.</p>';
    return;
  }
  const results = data.results || [];
  $('#results').innerHTML = results.length
    ? results.map((r) => `
      <a class="result" href="#/p/${encodeURIComponent(r.id)}">
        <span class="cat">${esc(r.categoryLabel)}</span>
        <h3>${esc(r.title)}</h3>
        ${r.snippet ? '<p>' + r.snippet + '</p>' : ''}
      </a>`).join('')
    : '<p class="empty">No pages matched. Try one word, or a simpler word.</p>';
  document.title = 'Search: ' + query + ' · Doomsday Wiki';
}

/* ---------- router ---------- */
function route() {
  document.body.classList.remove('nav-open');
  const hash = location.hash.replace(/^#/, '');
  if (hash.startsWith('/p/')) {
    showPage(decodeURIComponent(hash.slice(3)));
  } else if (hash.startsWith('/search/')) {
    const rest = hash.slice(8);
    const [q, qs] = rest.split('?');
    const params = new URLSearchParams(qs || '');
    showSearch(decodeURIComponent(q), params.get('cat') || '');
  } else {
    showHome();
    document.title = 'Doomsday Wiki';
  }
  highlightActive();
}

/* ---------- boot ---------- */
async function boot() {
  try {
    const tree = await api('/api/tree');
    state.tree = tree;
    state.stats = tree.stats;
  } catch (e) {
    main.innerHTML = '<div class="empty">Cannot reach the wiki server. Is it still running?</div>';
    return;
  }
  renderNav();
  renderStatus();
  route();
}

$('#menuBtn').addEventListener('click', () => document.body.classList.toggle('nav-open'));
$('#q').addEventListener('keydown', (ev) => {
  if (ev.key === 'Enter' && ev.target.value.trim()) {
    location.hash = '#/search/' + encodeURIComponent(ev.target.value.trim());
  }
});
$('#q').addEventListener('input', debounce((ev) => {
  const q = ev.target.value.trim();
  if (q.length > 1 && !location.hash.startsWith('#/search/')) {
    location.hash = '#/search/' + encodeURIComponent(q);
  }
}, 450));
document.addEventListener('keydown', (ev) => {
  if (ev.key === '/' && document.activeElement !== $('#q')) {
    ev.preventDefault();
    $('#q').focus();
  }
});
window.addEventListener('hashchange', () => {
  route();
  window.scrollTo({ top: 0 });
});

boot();
