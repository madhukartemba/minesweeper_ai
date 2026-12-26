# Web version

The Minesweeper AI as a web page: static files only, everything runs in the visitor's browser.

- `engine/engine.cpp`: the solver, copied from `Minesweeper AI new gfx final.cpp` (which stays as it was)
- `engine/test.cpp`: plays thousands of games without a browser and checks the fixes below
- `build.sh`: compiles the solver to `public/engine.js` and `public/engine.wasm` (needs Emscripten)
- `public/`: the page itself. The built solver is committed, so deploying needs no compiler.

```
g++ -std=gnu++17 -O2 -o /tmp/mstest engine/test.cpp && /tmp/mstest 1000
source ~/emsdk/emsdk_env.sh && ./build.sh
npx wrangler dev       # try it locally
npx wrangler deploy    # live for everyone
```

## What differs from the original solver

- Method 3 works in every number exactly once. The original could skip a number when all of its cells
  were pulled in through other numbers, which gave wrong mine chances.
- The table of layouts grows as needed (up to 50,000 rows), and counts are `double`, so they cannot overflow.
- Errors are reported to the page. The original printed a message and looped forever.
- The chance for cells away from the border no longer counts freshly flagged cells twice, and takes off
  the mines expected on the border.
- Method 1 no longer digs a cell that it flagged in the same pass.
- The first dig is safe even if a flag was placed before it, and flood fill leaves flags alone.
- An empty border (the AI making the first move) no longer writes outside its arrays.
- Methods 2 and 3 weigh every layout of the border by the number of ways the remaining mines fit in the
  other closed cells. The original counted all layouts equally, and method 3 ignored the mines left.
  The chances are now exact; the tests compare them with a full count of every possible board.

The font is VT323 by Peter Hull, under the SIL Open Font License.

`/seen.js` on the page counts visits anonymously. It comes from the separate `website-stats` Worker; the page works without it.
