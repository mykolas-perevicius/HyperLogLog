const { Sketch } = require("../docs/counters.js");
const assert = require("node:assert/strict");
const { execFileSync } = require("node:child_process");
const fs = require("node:fs");
const all = new Sketch(),
  even = new Sketch(),
  odd = new Sketch();
assert.equal(all.estimate(), 0);
const input = [
  "",
  "a\0b",
  "é",
  "🌻",
  "é",
  ...Array.from({ length: 20000 }, (_, i) => String(i)),
];
input.forEach((line, i) => {
  const bytes = Buffer.from(line);
  all.add(bytes);
  (i % 2 ? odd : even).add(bytes);
});
even.merge(odd);
assert.deepEqual(even.regs, all.regs);
const result = execFileSync("./hll", ["count", "--compare", "-o", "js-test"], {
  input: input.join("\n"),
  encoding: "utf8",
});
assert.equal(Number(result.split("\n")[0]), Math.round(all.estimate()));
assert.ok(result.includes("sort -u: 20004,"));
const image = fs.readFileSync("js-test");
assert.deepEqual(Buffer.from(all.regs), image.subarray(13, -4));
console.log("All 4096 browser registers match C");
