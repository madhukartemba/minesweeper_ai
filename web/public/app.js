'use strict';
const $ = (id) => document.getElementById(id);
const canvas = $('board'), ctx = canvas.getContext('2d');
const SIZES = { easy: [10, 10, 10], medium: [16, 16, 40], hard: [16, 30, 99] };
const NUMBERS = ['', '#55ffff', '#55ff55', '#ff5555', '#ff55ff', '#ffff55', '#ffaa55', '#ffffff', '#aaaaaa'];
const FRAME = { 1: '#55ff55', 2: '#5555ff', 3: '#0000aa', 4: '#ffff55', 11: '#00aa00', 12: '#ffff55', 13: '#ff5555', 14: '#aa0000' };

let size = 'easy', rows = 10, cols = 10, mines = 10, cell = 32;
let state = null, overlay = null, progress = 0;
let cursor = { r: 0, c: 0, show: false };
let busy = false, auto = false, flagMode = false, note = '';
let startedAt = 0, stoppedAt = 0;

/* ---- talking to the solver ---- */
function makeWorker(onExtra) {
  const w = new Worker('worker.js'), waiting = new Map();
  let id = 0;
  w.onmessage = ({ data }) => {
    if (data.id) { waiting.get(data.id)(data); waiting.delete(data.id); } else onExtra(data);
  };
  w.onerror = () => setStatus('The solver could not start in this browser', 'lost');
  return { ask: (cmd, args) => new Promise((done) => { waiting.set(++id, done); w.postMessage({ id, cmd, ...args }); }) };
}
let frames = [];
const solver = makeWorker((f) => frames.push(f));

/* ---- drawing ---- */
function fit() {
  const room = canvas.parentElement.clientWidth;
  const tall = Math.max(320, innerHeight - 260);
  cell = Math.max(21, Math.min(40, Math.floor(Math.min((room - 1) / cols, (tall - 1) / rows))));
  const dpr = window.devicePixelRatio || 1, w = cols * cell + 1, h = rows * cell + 1;
  canvas.style.width = w + 'px'; canvas.style.height = h + 'px';
  canvas.width = Math.round(w * dpr); canvas.height = Math.round(h * dpr);
  ctx.setTransform(canvas.width / w, 0, 0, canvas.height / h, 0, 0);
  draw();
}

function text(s, r, c, color, scale) {
  ctx.fillStyle = color;
  ctx.font = `${Math.round(cell * scale)}px VT323, monospace`;
  ctx.fillText(s, c * cell + cell / 2 + 1, r * cell + cell / 2 + 1);
}

function mine(r, c, color) {
  const x = c * cell + cell / 2 + 0.5, y = r * cell + cell / 2 + 0.5, a = cell * 0.24;
  ctx.fillStyle = ctx.strokeStyle = color;
  ctx.lineWidth = Math.max(1.5, cell / 14);
  ctx.beginPath(); ctx.arc(x, y, a, 0, 7); ctx.fill();
  ctx.beginPath();
  for (let i = 0; i < 4; i++) {
    const dx = Math.cos(i * Math.PI / 4) * a * 1.5, dy = Math.sin(i * Math.PI / 4) * a * 1.5;
    ctx.moveTo(x - dx, y - dy); ctx.lineTo(x + dx, y + dy);
  }
  ctx.stroke();
}

function flag(r, c, color) {
  const x = c * cell + 0.5, y = r * cell + 0.5, u = cell / 16;
  ctx.fillStyle = color;
  ctx.fillRect(x + 5 * u, y + 3 * u, 1.6 * u, 10.5 * u);
  ctx.beginPath(); ctx.moveTo(x + 6 * u, y + 3 * u); ctx.lineTo(x + 12.5 * u, y + 5.8 * u); ctx.lineTo(x + 6 * u, y + 8.6 * u); ctx.fill();
}

function draw() {
  if (!state) return;
  const over = state.status !== 0 && !overlay, showOdds = $('showodds').checked && !overlay && !over;
  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, cols * cell + 1, rows * cell + 1);
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  for (let r = 0; r < rows; r++) for (let c = 0; c < cols; c++) {
    const i = r * cols + c, v = state.board[i], x = c * cell + 1, y = r * cell + 1, s = cell - 1;
    if (v > 0) { text(v, r, c, NUMBERS[v], 0.95); continue; }
    if (v === 0) { ctx.fillStyle = '#00585c'; ctx.fillRect(x, y, s, s); continue; }
    const isMine = over && state.mines[i] === -1;
    if (over && i === state.boom) { ctx.fillStyle = '#ff5555'; ctx.fillRect(x, y, s, s); mine(r, c, '#000'); continue; }
    if (v === -1) {
      flag(r, c, over && !isMine ? '#ff5555' : '#ffff55');
      if (over && !isMine) text('x', r, c, '#ffffff', 0.9);
      continue;
    }
    const o = overlay && overlay[i], p = showOdds ? state.odds[i] : -1;
    ctx.fillStyle = o ? FRAME[o] : '#d8d8d8';
    ctx.fillRect(x, y, s, s);
    if (isMine) mine(r, c, '#000');
    else if (p >= 0) {
      const pct = Math.round(p * 100);
      ctx.fillStyle = p === 0 ? '#55ff55' : p === 1 ? '#ff5555' : '#d8d8d8'; ctx.fillRect(x, y, s, s);
      text(p > 0 && pct === 0 ? '<1' : p < 1 && pct === 100 ? '99' : pct, r, c, '#000', pct === 100 ? 0.6 : 0.72);
    }
  }
  ctx.strokeStyle = '#6a6a6a'; ctx.lineWidth = 1; ctx.beginPath();
  for (let r = 0; r <= rows; r++) { ctx.moveTo(0, r * cell + 0.5); ctx.lineTo(cols * cell + 1, r * cell + 0.5); }
  for (let c = 0; c <= cols; c++) { ctx.moveTo(c * cell + 0.5, 0); ctx.lineTo(c * cell + 0.5, rows * cell + 1); }
  ctx.stroke();
  if (cursor.show) { ctx.strokeStyle = '#ffff55'; ctx.lineWidth = 3; ctx.strokeRect(cursor.c * cell + 2, cursor.r * cell + 2, cell - 3, cell - 3); }
}

/* ---- status line, clock and buttons ---- */
function setStatus(s, cls = '') { const el = $('status'); if (el.textContent !== s) el.textContent = s; el.className = cls; }
function refresh() {
  $('left').textContent = state.minesLeft;
  if (state.status && !stoppedAt) stoppedAt = Date.now();
  const over = state.status !== 0;
  if (state.status === 1) setStatus('Solved!', 'won');
  else if (state.status === 2) setStatus('Hit a mine', 'lost');
  else setStatus(note || (busy ? 'Thinking' : 'Your move'));
  $('step').disabled = over || busy || auto;
  $('auto').disabled = over && !auto;
  $('auto').textContent = auto ? 'Stop' : 'AI finishes the game';
  $('auto').classList.toggle('on', auto);
  const el = $('elsewhere'), p = state.elsewhere;
  el.hidden = !$('showodds').checked || over || busy || auto || !(p >= 0);
  el.textContent = `Mine chance of the other closed cells: ${p > 0 && p < 0.005 ? 'under 1' : Math.round(p * 100)}%`;
  draw();
}
function clock() { $('time').textContent = startedAt ? Math.floor(((stoppedAt || Date.now()) - startedAt) / 1000) : 0; }
setInterval(clock, 250);
function start() { if (!startedAt) startedAt = Date.now(); }

/* ---- playing ---- */
let gameNo = 0;
async function newGame() {
  auto = false; gameNo++; const mine = gameNo;
  let [r, c, m] = SIZES[size] || SIZES.custom;
  // On a narrow screen a wide board is turned on its side
  if (size === 'hard' && innerWidth < 660) [r, c] = [c, r];
  const s = await solver.ask('new', { rows: r, cols: c, mines: m, seed: crypto.getRandomValues(new Uint32Array(1))[0] });
  if (mine !== gameNo) return;
  rows = r; cols = c; mines = m; state = s; frames = []; overlay = null; note = ''; busy = false;
  startedAt = stoppedAt = 0; cursor = { r: 0, c: 0, show: document.activeElement === canvas && cursor.show };
  clock(); fit(); refresh();
}

async function act(cmd, r, c) {
  if (!state || busy || auto || state.status || r < 0 || c < 0 || r >= rows || c >= cols) return;
  const mine = gameNo; busy = true; start(); note = '';
  const s = await solver.ask(cmd, { r, c });
  if (mine !== gameNo) return;
  state = s; busy = false; refresh();
  if ($('showodds').checked) await odds();
}

const pause = (ms) => new Promise((ok) => setTimeout(ok, ms));
const nextFrame = () => new Promise((ok) => { const t = setTimeout(ok, 60); requestAnimationFrame(() => { clearTimeout(t); ok(); }); });

async function think(play) {
  const mine = gameNo, speed = $('speed').value;
  busy = true; frames = []; note = '';
  if (play) start();
  let done = null;
  const timer = setTimeout(refresh, 150);
  solver.ask('ai', { method: +$('method').value, play, frames: play && speed !== 'off' }).then((s) => { done = s; });
  while (!done || (frames.length && play)) {
    if (mine !== gameNo) { clearTimeout(timer); return false; }
    // After "Stop", skip the rest of the animation
    if (done && !auto && play === 'auto') break;
    const f = frames.shift();
    if (f) { overlay = f.overlay; progress = f.progress; draw(); }
    if (f && speed === 'slow') await pause(110); else await nextFrame();
  }
  clearTimeout(timer);
  if (mine !== gameNo) return false;
  overlay = null; frames = []; busy = false; state = done;
  if (!done.ok) note = 'No layout fits. Is a flag wrong?';
  else if (done.fallback) note = 'Too big for this method, used simple rules';
  refresh();
  return done.ok;
}

async function odds() {
  // Simple rules have no real odds, so show the ones from method 3
  if (!state || state.status || busy || auto) return;
  const mine = gameNo; busy = true;
  const s = await solver.ask('ai', { method: 3, play: false, frames: false });
  if (mine !== gameNo) return;
  busy = false;
  if (!s.ok) note = 'No layout fits. Is a flag wrong?';
  else if (s.fallback) note = 'Too complex to work out chances';
  state = s; refresh();
}

$('step').onclick = async () => { if (!busy && !auto && state && !state.status) { await think(true); if ($('showodds').checked && !note) odds(); } };
$('auto').onclick = async () => {
  if (auto) { auto = false; refresh(); return; }
  if (busy || !state || state.status) return;
  const mine = gameNo; auto = true; refresh();
  while (auto && mine === gameNo && !state.status) {
    if (!(await think('auto')) || state.status) break;
    await pause($('speed').value === 'slow' ? 500 : 120);
  }
  if (mine !== gameNo) return;
  auto = false; refresh();
  if ($('showodds').checked && !note) odds();
};
$('new').onclick = newGame;
$('showodds').onchange = () => { if ($('showodds').checked) odds(); if (state) refresh(); };
$('flagmode').onclick = () => { flagMode = !flagMode; $('flagmode').setAttribute('aria-pressed', flagMode); };
$('method').onchange = legend;
$('speed').onchange = legend;
function legend() {
  const m = $('method').value, off = $('speed').value === 'off';
  $('legend3').hidden = m !== '3' || off; $('legend2').hidden = m !== '2' || off;
}

/* ---- choosing a board ---- */
const sizeButtons = [...document.querySelectorAll('[data-size]')];
function markSize() { for (const b of sizeButtons) b.setAttribute('aria-pressed', b.dataset.size === size); }
for (const b of sizeButtons) b.onclick = () => {
  const custom = b.dataset.size === 'custom';
  $('custom').hidden = !custom; b.parentElement.lastElementChild.setAttribute('aria-expanded', custom);
  if (custom) { $('custom').rows.focus(); if (!SIZES.custom) return; }
  size = b.dataset.size; markSize(); newGame();
};
$('custom').onsubmit = (ev) => {
  ev.preventDefault();
  const f = ev.target, r = +f.rows.value, c = +f.cols.value, m = +f.mines.value, most = r * c - 9;
  $('custom-error').textContent = r * c < 10 ? 'The board needs at least 10 cells.' : m > most ? `This board has room for ${most} mines at most.` : '';
  if ($('custom-error').textContent) return;
  SIZES.custom = [r, c, m]; size = 'custom'; markSize(); newGame();
};

/* ---- mouse, touch and keyboard ---- */
const at = (ev) => { const b = canvas.getBoundingClientRect(); return [Math.floor((ev.clientY - b.top) / cell), Math.floor((ev.clientX - b.left) / cell)]; };
let hold = 0, held = false, from = null;
canvas.addEventListener('pointerdown', (ev) => {
  cursor.show = false; held = false; from = [ev.clientX, ev.clientY];
  if (ev.pointerType === 'mouse') return;
  const spot = at(ev);
  hold = setTimeout(() => { held = true; navigator.vibrate?.(20); act('flag', ...spot); }, 380);
});
canvas.addEventListener('pointermove', (ev) => { if (from && Math.hypot(ev.clientX - from[0], ev.clientY - from[1]) > 10) clearTimeout(hold); });
for (const e of ['pointerup', 'pointercancel', 'pointerleave']) canvas.addEventListener(e, () => clearTimeout(hold));
canvas.addEventListener('click', (ev) => { if (held) { held = false; return; } act(flagMode ? 'flag' : 'dig', ...at(ev)); });
canvas.addEventListener('contextmenu', (ev) => { ev.preventDefault(); if (ev.pointerType !== 'touch' && !held) act('flag', ...at(ev)); });
canvas.addEventListener('keydown', (ev) => {
  const move = { ArrowUp: [-1, 0], ArrowDown: [1, 0], ArrowLeft: [0, -1], ArrowRight: [0, 1] }[ev.key];
  if (move) {
    cursor.r = Math.min(rows - 1, Math.max(0, cursor.r + (cursor.show ? move[0] : 0)));
    cursor.c = Math.min(cols - 1, Math.max(0, cursor.c + (cursor.show ? move[1] : 0)));
    cursor.show = true; draw();
  } else if ((ev.key === 'Enter' || ev.key === ' ') && cursor.show) act('dig', cursor.r, cursor.c);
  else if (ev.key.toLowerCase() === 'f' && cursor.show && !ev.ctrlKey && !ev.metaKey) act('flag', cursor.r, cursor.c);
  else return;
  ev.preventDefault();
});
canvas.addEventListener('blur', () => { cursor.show = false; draw(); });

/* ---- the batch of games ---- */
let bench = null;
function showBench(b) {
  $('bench-out').textContent = `Won ${b.wins} of ${b.games} (${Math.round(100 * b.wins / b.games)}%), ${b.ms < 10 ? b.ms.toFixed(1) : Math.round(b.ms)} ms per game`;
  $('bench-bar').style.width = 100 * b.games / b.of + '%';
}
$('bench').onclick = async () => {
  bench ??= makeWorker(showBench);
  $('bench').disabled = true; $('bench-out').textContent = 'Playing'; $('bench-bar').style.width = 0;
  const [r, c, m] = SIZES[size];
  // Brute force is slow, so it plays fewer games
  showBench(await bench.ask('bench', { rows: r, cols: c, mines: m, method: +$('method').value, games: $('method').value === '2' ? 20 : 200 }));
  $('bench').disabled = false;
};
$('method').addEventListener('change', () => { $('bench').textContent = `Play ${$('method').value === '2' ? 20 : 200} games`; });

if (matchMedia('(prefers-reduced-motion: reduce)').matches) $('speed').value = 'off';
let lastRoom = 0;
new ResizeObserver(() => { const w = canvas.parentElement.clientWidth; if (w !== lastRoom && state) { lastRoom = w; fit(); } }).observe(canvas.parentElement);
document.fonts.load('20px VT323').then(draw);
markSize(); legend(); newGame();
