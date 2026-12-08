/* kmviz front end. The solver lives in kmviz.js (Emscripten). */

const EXAMPLES = [
  {
    id: "wrap",
    name: "AB + B'D' - wrapping groups",
    n: 4,
    ones: "0, 2, 8, 10, 12, 13, 14, 15",
    dc: "",
  },
  { id: "or", name: "A + B", n: 2, ones: "1, 2, 3", dc: "" },
  { id: "majority", name: "AB + AC + BC", n: 3, ones: "3, 5, 6, 7", dc: "" },
  { id: "dc", name: "Don't-cares → C", n: 3, ones: "1, 3, 7", dc: "0, 2, 5" },
  { id: "petrick", name: "Petrick's method", n: 3, ones: "0, 1, 2, 5, 6, 7", dc: "" },
  {
    id: "five",
    name: "5 variables - A'",
    n: 5,
    ones: "0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15",
    dc: "",
  },
];

const COLORS = ["#c0392b", "#1f8a70", "#2c6fbb", "#c48a12", "#7b4ea3", "#c43b78", "#0e7c86", "#5b7f3a"];

const varsEl = document.getElementById("vars");
const exampleEl = document.getElementById("example");
const onesEl = document.getElementById("ones");
const dcEl = document.getElementById("dcs");
const errorEl = document.getElementById("error");
const mapsEl = document.getElementById("maps");
const legendEl = document.getElementById("legend");
const exprEl = document.getElementById("expr");
const primesEl = document.getElementById("primes");

let solver = null;
let nvars = 4;
let values = [];
let lockInputs = false;

function varName(index) {
  return String.fromCharCode(65 + index);
}

function grayCodes(bits) {
  const codes = [0];
  for (let bit = 0; bit < bits; bit++) {
    const add = 1 << bit;
    for (let i = codes.length - 1; i >= 0; i--) codes.push(codes[i] | add);
  }
  return codes;
}

function bitString(value, bits) {
  if (bits <= 0) return "";
  return value.toString(2).padStart(bits, "0");
}

function parseList(text) {
  const parts = text.trim() === "" ? [] : text.trim().split(/[\s,]+/);
  const numbers = [];
  for (const part of parts) {
    if (!/^\d+$/.test(part)) throw new Error("invalid term: " + part);
    numbers.push(Number(part));
  }
  return numbers;
}

function showError(message) {
  errorEl.textContent = message;
}

function clearError() {
  errorEl.textContent = "";
}

function layoutOf(n) {
  const split = n > 4 ? n - 4 : 0;
  const inner = n - split;
  const rowBits = Math.floor(inner / 2);
  const colBits = inner - rowBits;
  return { split, rowBits, colBits };
}

function mapSlots(split) {
  if (split <= 0) return [{ fixed: 0, row: 0, col: 0 }];
  if (split === 1) {
    return [
      { fixed: 0, row: 0, col: 0 },
      { fixed: 1, row: 0, col: 1 },
    ];
  }
  return [0, 1, 2, 3].map((fixed) => ({
    fixed,
    row: (fixed >> 1) & 1,
    col: fixed & 1,
  }));
}

function decodeMinterm(minterm, layout) {
  const colMask = (1 << layout.colBits) - 1;
  const rowMask = (1 << layout.rowBits) - 1;
  return {
    fixed: layout.split ? minterm >> (layout.rowBits + layout.colBits) : 0,
    row: (minterm >> layout.colBits) & rowMask,
    col: minterm & colMask,
  };
}

function syncInputs() {
  const ones = [];
  const dcs = [];
  values.forEach((value, index) => {
    if (value === 1) ones.push(index);
    else if (value === 2) dcs.push(index);
  });
  lockInputs = true;
  onesEl.value = ones.join(", ");
  dcEl.value = dcs.join(", ");
  lockInputs = false;
}

function applyInputs() {
  const ones = parseList(onesEl.value);
  const dcs = parseList(dcEl.value);
  const next = Array(1 << nvars).fill(0);
  const space = 1 << nvars;
  for (const minterm of ones) {
    if (minterm >= space) throw new Error("minterm out of range: " + minterm);
    next[minterm] = 1;
  }
  for (const minterm of dcs) {
    if (minterm >= space) throw new Error("don't-care out of range: " + minterm);
    if (next[minterm] === 1) {
      throw new Error("term listed as both minterm and don't-care: " + minterm);
    }
    next[minterm] = 2;
  }
  values = next;
}

function setVariables(n, keep) {
  const previous = keep ? values.slice() : [];
  nvars = n;
  varsEl.value = String(n);
  values = Array(1 << n).fill(0);
  for (let i = 0; i < previous.length && i < values.length; i++) values[i] = previous[i];
}

function loadExample(example) {
  setVariables(example.n, false);
  lockInputs = true;
  onesEl.value = example.ones;
  dcEl.value = example.dc;
  lockInputs = false;
  exampleEl.value = example.id;
  applyInputs();
  solve();
}

function linearIntervals(indices, mod) {
  const set = new Set(indices);
  if (set.size === 0) return [];
  if (set.size === mod) return [[0, mod - 1]];
  const sorted = [...set].sort((a, b) => a - b);
  if (sorted[sorted.length - 1] - sorted[0] + 1 === sorted.length) {
    return [[sorted[0], sorted[sorted.length - 1]]];
  }
  const missing = [];
  for (let i = 0; i < mod; i++) if (!set.has(i)) missing.push(i);
  if (missing[missing.length - 1] - missing[0] + 1 !== missing.length) return null;
  const start = (missing[missing.length - 1] + 1) % mod;
  const end = missing[0] === 0 ? mod - 1 : missing[0] - 1;
  if (start <= end) return [[start, end]];
  return [
    [start, mod - 1],
    [0, end],
  ];
}

function rgba(hex, alpha) {
  const n = parseInt(hex.slice(1), 16);
  return `rgba(${(n >> 16) & 255}, ${(n >> 8) & 255}, ${n & 255}, ${alpha})`;
}

function addLoop(mapEl, r0, c0, r1, c1, color, inset) {
  const a = mapEl.querySelector(`[data-r="${r0}"][data-c="${c0}"]`);
  const b = mapEl.querySelector(`[data-r="${r1}"][data-c="${c1}"]`);
  if (!a || !b) return;
  const mapRect = mapEl.getBoundingClientRect();
  const ar = a.getBoundingClientRect();
  const br = b.getBoundingClientRect();
  const loop = document.createElement("div");
  loop.className = "loop";
  loop.style.left = `${ar.left - mapRect.left + inset}px`;
  loop.style.top = `${ar.top - mapRect.top + inset}px`;
  loop.style.width = `${Math.max(8, br.right - ar.left - inset * 2)}px`;
  loop.style.height = `${Math.max(8, br.bottom - ar.top - inset * 2)}px`;
  loop.style.borderColor = color;
  loop.style.background = rgba(color, 0.14);
  mapEl.appendChild(loop);
}

function paintGroups(primes, layout, rowGray, colGray) {
  const used = primes.filter((prime) => prime.used);
  used.forEach((prime, groupIndex) => {
    const color = COLORS[groupIndex % COLORS.length];
    const byMap = new Map();
    for (const minterm of prime.cells) {
      const decoded = decodeMinterm(minterm, layout);
      const point = {
        r: rowGray.indexOf(decoded.row),
        c: colGray.indexOf(decoded.col),
      };
      if (!byMap.has(decoded.fixed)) byMap.set(decoded.fixed, []);
      byMap.get(decoded.fixed).push(point);
    }
    for (const [fixed, points] of byMap) {
      const mapEl = mapsEl.querySelector(`.map[data-fixed="${fixed}"]`);
      if (!mapEl) continue;
      const rows = linearIntervals(points.map((point) => point.r), rowGray.length);
      const cols = linearIntervals(points.map((point) => point.c), colGray.length);
      const inset = 3 + (groupIndex % 4) * 3;
      if (!rows || !cols) {
        for (const point of points) addLoop(mapEl, point.r, point.c, point.r, point.c, color, inset);
        continue;
      }
      for (const [r0, r1] of rows) {
        for (const [c0, c1] of cols) addLoop(mapEl, r0, c0, r1, c1, color, inset);
      }
    }
  });

  legendEl.replaceChildren();
  used.forEach((prime, groupIndex) => {
    const color = COLORS[groupIndex % COLORS.length];
    const item = document.createElement("span");
    item.className = "swatch";
    const swatch = document.createElement("i");
    swatch.style.borderColor = color;
    swatch.style.background = rgba(color, 0.35);
    item.append(swatch, document.createTextNode(prime.expr + (prime.essential ? " essential" : "")));
    legendEl.appendChild(item);
  });
}

function renderMap(primes) {
  const layout = layoutOf(nvars);
  const rowGray = grayCodes(layout.rowBits);
  const colGray = grayCodes(layout.colBits);
  const cell = nvars >= 5 ? 44 : 58;
  const label = nvars >= 5 ? 46 : 54;
  mapsEl.style.gridTemplateColumns = layout.split === 2 ? "repeat(2, max-content)" : "repeat(auto-fit, max-content)";
  mapsEl.replaceChildren();

  const rowVarNames = Array.from({ length: layout.rowBits }, (_, i) => varName(layout.split + i)).join("");
  const colVarNames = Array.from({ length: layout.colBits }, (_, i) => varName(layout.split + layout.rowBits + i)).join("");

  for (const slot of mapSlots(layout.split)) {
    const block = document.createElement("div");
    block.className = "map-block";
    block.style.gridRow = String(slot.row + 1);
    block.style.gridColumn = String(slot.col + 1);
    if (layout.split > 0) {
      const title = document.createElement("div");
      title.className = "map-title";
      const names = [];
      for (let i = 0; i < layout.split; i++) {
        const bit = layout.split - 1 - i;
        names.push(`${varName(i)}=${(slot.fixed >> bit) & 1}`);
      }
      title.textContent = names.join("  ");
      block.appendChild(title);
    }

    const map = document.createElement("div");
    map.className = "map";
    map.dataset.fixed = String(slot.fixed);
    map.style.gridTemplateColumns = `${label}px repeat(${colGray.length}, ${cell}px)`;
    map.style.gridTemplateRows = `${label}px repeat(${rowGray.length}, ${cell}px)`;

    const corner = document.createElement("div");
    corner.className = "corner";
    const rows = document.createElement("span");
    rows.className = "rows";
    rows.textContent = rowVarNames;
    const cols = document.createElement("span");
    cols.className = "cols";
    cols.textContent = colVarNames;
    corner.append(rows, cols);
    map.appendChild(corner);

    for (const code of colGray) {
      const head = document.createElement("div");
      head.className = "colhead";
      head.textContent = bitString(code, layout.colBits);
      map.appendChild(head);
    }
    rowGray.forEach((rowCode, rowIndex) => {
      const head = document.createElement("div");
      head.className = "rowhead";
      head.textContent = bitString(rowCode, layout.rowBits);
      map.appendChild(head);
      colGray.forEach((colCode, colIndex) => {
        const minterm = (slot.fixed << (layout.rowBits + layout.colBits)) | (rowCode << layout.colBits) | colCode;
        const button = document.createElement("button");
        button.type = "button";
        button.className = "cell " + ["v0", "v1", "vx"][values[minterm]];
        button.dataset.m = String(minterm);
        button.dataset.r = String(rowIndex);
        button.dataset.c = String(colIndex);
        button.title = `minterm ${minterm}`;
        const idx = document.createElement("span");
        idx.className = "idx";
        idx.textContent = String(minterm);
        const val = document.createElement("span");
        val.className = "val";
        val.textContent = values[minterm] === 2 ? "X" : String(values[minterm]);
        button.append(idx, val);
        button.addEventListener("click", () => {
          values[minterm] = (values[minterm] + 1) % 3;
          exampleEl.value = "custom";
          syncInputs();
          solve();
        });
        map.appendChild(button);
      });
    });
    block.appendChild(map);
    mapsEl.appendChild(block);
  }

  paintGroups(primes, layout, rowGray, colGray);
}

function renderPrimes(primes) {
  primesEl.replaceChildren();
  if (!primes.length) {
    const item = document.createElement("li");
    item.className = "empty";
    item.textContent = "No prime implicants.";
    primesEl.appendChild(item);
    return;
  }
  for (const prime of primes) {
    const item = document.createElement("li");
    const name = document.createElement("span");
    name.textContent = prime.expr;
    const cells = document.createElement("span");
    cells.className = "cells";
    cells.textContent = "m(" + prime.cells.join(",") + ")";
    const tag = document.createElement("span");
    tag.className = "tag" + (prime.essential ? " essential" : prime.used ? " cover" : "");
    tag.textContent = prime.essential ? "essential" : prime.used ? "in cover" : "not used";
    item.append(name, cells, tag);
    primesEl.appendChild(item);
  }
}

function solve() {
  if (!solver) return;
  let result;
  try {
    applyInputs();
    clearError();
    result = JSON.parse(solver.solve(nvars, onesEl.value, dcEl.value));
  } catch (error) {
    showError(error.message);
    exprEl.textContent = "-";
    renderPrimes([]);
    renderMap([]);
    return;
  }
  if (!result.ok) {
    showError(result.error || "solver failed");
    exprEl.textContent = "-";
    renderPrimes([]);
    renderMap([]);
    return;
  }
  clearError();
  exprEl.textContent = result.expression;
  renderPrimes(result.primes);
  renderMap(result.primes);
}

function fillExamples() {
  for (const example of EXAMPLES) {
    const option = document.createElement("option");
    option.value = example.id;
    option.textContent = example.name;
    exampleEl.appendChild(option);
  }
  const custom = document.createElement("option");
  custom.value = "custom";
  custom.textContent = "Custom";
  exampleEl.appendChild(custom);
}

function exampleFromQuery() {
  const params = new URLSearchParams(location.search);
  const id = params.get("example");
  if (!id) return EXAMPLES[0];
  return EXAMPLES.find((example) => example.id === id) || EXAMPLES[0];
}

function boot(mod) {
  solver = mod;
  fillExamples();
  varsEl.addEventListener("change", () => {
    setVariables(Number(varsEl.value), true);
    exampleEl.value = "custom";
    syncInputs();
    solve();
  });
  exampleEl.addEventListener("change", () => {
    const example = EXAMPLES.find((item) => item.id === exampleEl.value);
    if (example) loadExample(example);
  });
  const onType = () => {
    if (lockInputs) return;
    exampleEl.value = "custom";
    solve();
  };
  onesEl.addEventListener("input", onType);
  dcEl.addEventListener("input", onType);
  document.getElementById("solve").addEventListener("click", solve);
  document.getElementById("clear").addEventListener("click", () => {
    values = Array(1 << nvars).fill(0);
    exampleEl.value = "custom";
    syncInputs();
    solve();
  });
  loadExample(exampleFromQuery());
}

const factory = typeof createKmviz === "function" ? createKmviz() : null;
if (!factory) {
  showError("Solver failed to load.");
} else {
  Promise.resolve(factory).then(boot).catch((error) => {
    showError("Solver failed to load: " + error);
  });
}
