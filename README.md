kmviz
=====

kmviz is a small Karnaugh-map minimizer. The solver is using Quine–McCluskey
algorithm, written in C++ and compiled to WebAssembly. The page in `docs/`
lets you click K-map cells or type minterm lists and shows the sum-of-products (SOP)
expression, the prime implicants, and the groups drawn on the map.

Try it live: [rniczh.github.io/kmviz](https://rniczh.github.io/kmviz) 🎉

What it minimizes
=================

Variable A is the most significant bit of the minterm number. Don't-cares may
be used to form larger prime implicants, and they are not required in the
cover. The chart takes essential prime implicants first, then covers whatever
remains with Petrick's method. If that chart is too large to expand, the
solver falls back to a greedy set cover.

The solver accepts 1 to 16 variables. The page draws maps for 2 to 6 variables
(one map through 4 variables, two maps for 5, and four maps for 6).


Build
=====

Native tools need `GNU Make` and a C++20 compiler (`g++`). WebAssembly needs
[Emscripten](https://emscripten.org/) (`em++` / `emcc`) on your `PATH`.

```shell
make
make test
make wasm
```

`make` builds the `kmviz` CLI and the `kmviz_test` binary. `make wasm` runs
`em++` and refreshes `docs/kmviz.js` and `docs/kmviz.wasm`. The flags are in
the Makefile (`--bind`, `MODULARIZE`, `EXPORT_NAME=createKmviz`).

`DEBUG=1 make test` rebuilds the tests with address and undefined-behavior
sanitizers.


Run locally
===========

The site is committed, so Emscripten is optional if you only want to try it:

```shell
cd docs
python3 -m http.server 8000
```

Open `http://127.0.0.1:8000/`. Cells cycle through 0, 1, and X. The expression
updates as you edit.

The CLI prints the same expression and the prime implicants (`essential` marks
a prime that is the only cover of some minterm):

```shell
./kmviz 4 0,2,8,10,12,13,14,15
./kmviz 3 1,3,7 0,2,5
```


Tests
=====

```shell
make test
```

`kmviz_test` runs a few examples (don't-cares, a group that wraps
around the map, and a case where Petrick has more than one best answer). For
every case it also double-checks two things on its own: the primes match a
separate enumeration, and the cover it picks is a true minimum among those
primes.


Examples
========

| Variables | Minterms | Don't-cares | Result |
| --- | --- | --- | --- |
| 2 | 1, 2, 3 | | `A + B` |
| 3 | 3, 5, 6, 7 | | `AB + AC + BC` |
| 3 | 1, 3, 7 | 0, 2, 5 | `C` |
| 3 | 0, 1, 2, 5, 6, 7 | | `A'B' + AC + BC'` |
| 4 | 0, 2, 8, 10, 12, 13, 14, 15 | | `AB + B'D'` |


License
=======

MIT. See `LICENSE`.
