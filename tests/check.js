const assert = require("node:assert/strict");
const { Counters, rank32 } = require("../docs/counters.js");
const rows = require("node:fs")
  .readFileSync(process.argv[2], "utf8")
  .trim()
  .split("\n");
assert.equal(rank32(0, 7), 26);
assert.equal(rank32(128, 7), 1);
assert.equal(rows.length, 3 * 512 * 4);

let counters;
const errors = new Map();
for (const row of rows) {
  const [p, seed, n, ...expected] = row.split(" ").map(Number);
  if (!n) counters = new Counters(p, seed);
  while (counters.events < n) counters.add(counters.events + 1);
  const estimates = counters.estimates();
  estimates.forEach((value, i) => {
    assert.ok(Math.abs(value - expected[i]) <= 1e-10 * Math.max(1, value), row);
    if (!n) assert.equal(value, 0);
  });
  if (n !== 32768) continue;
  const m = 1 << p;
  if (!errors.has(m)) errors.set(m, [0, 0, 0, 0]);
  estimates.forEach((x, i) => (errors.get(m)[i] += (x / n - 1) ** 2));
}

// Asymptotic standard errors are statistical scales, not per-run limits.
for (const [m, squares] of errors) {
  const reference = [
    Math.SQRT1_2,
    0.78 / Math.sqrt(m / 4),
    1.3 / Math.sqrt(m),
    1.04 / Math.sqrt(m),
  ];
  const rms = squares.map((x) => Math.sqrt(x / 512));
  console.log(
    m,
    "bytes, RMS %",
    rms.map((x) => (100 * x).toFixed(2)),
  );
  rms.forEach((x, i) => assert.ok(Math.abs(x / reference[i] - 1) < 0.15));
}
for (let p = 6; p <= 10; p++) {
  const stream = new Counters(p, 77);
  for (let i = 1; i <= 1000; i++) stream.add(i);
  const before = stream.estimates();
  for (let i = 1; i <= 1000; i++) stream.add(i);
  assert.deepEqual(stream.estimates().slice(1), before.slice(1));
  assert.equal(stream.events, 2000);
}
