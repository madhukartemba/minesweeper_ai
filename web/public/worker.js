// Runs the C++ solver away from the page, so the page never freezes while it thinks.
importScripts('engine.js');

let e, cells = 0;
const ready = createEngine({
  onFrame: (overlay, progress) => postMessage({ type: 'frame', overlay, progress }),
}).then((m) => { e = m; });

function state(extra) {
  const at = e._ms_board() >> 2;
  const status = e._ms_status();
  const odds = e._ms_odds() >> 2;
  const mines = e._ms_mines() >> 2;
  return {
    type: 'state',
    board: e.HEAP32.slice(at, at + cells),
    odds: e.HEAPF32.slice(odds, odds + cells),
    mines: status === 0 ? null : e.HEAP32.slice(mines, mines + cells),
    status,
    boom: e._ms_boom(),
    elsewhere: e._ms_other_chance(),
    minesLeft: e._ms_mines_left(),
    ...extra,
  };
}

const run = {
  new({ rows, cols, mines, seed }) {
    if (!e._ms_new(rows, cols, mines, seed)) return { type: 'refused' };
    cells = rows * cols;
    return state();
  },
  dig({ r, c }) { e._ms_dig(r, c); return state(); },
  flag({ r, c }) { e._ms_flag(r, c); return state(); },
  ai({ method, play, frames }) {
    e._ms_frames(frames ? 1 : 0);
    const ok = e._ms_ai(method, play ? 1 : 0);
    return state({ ai: true, played: play, ok: !!ok, fallback: !!e._ms_used_fallback(), error: ok ? '' : e.UTF8ToString(e._ms_error()) });
  },
  // Plays whole games without drawing them
  bench({ rows, cols, mines, method, games }) {
    e._ms_frames(0);
    let wins = 0, spent = 0, posted = performance.now();
    for (let g = 1; g <= games; g++) {
      e._ms_new(rows, cols, mines, (Math.random() * 4294967296) >>> 0);
      const t0 = performance.now();
      while (e._ms_status() === 0 && e._ms_ai(method, 1));
      spent += performance.now() - t0;
      if (e._ms_status() === 1) wins++;
      if (performance.now() - posted > 80) {
        posted = performance.now();
        postMessage({ type: 'bench', wins, games: g, of: games, ms: spent / g });
      }
    }
    return { type: 'bench', wins, games, of: games, ms: spent / games, done: true };
  },
};

onmessage = async ({ data }) => {
  await ready;
  postMessage({ ...run[data.cmd](data), id: data.id });
};
