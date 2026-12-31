const assert = require("node:assert/strict");
const { execFileSync, spawnSync } = require("node:child_process");
const fs = require("node:fs");
const {
  scanTable,
  ColumnCount,
  guessSeparator,
  stripBOM,
  previewColumns,
  intersection,
} = require("../docs/tables.js");
const { Sketch } = require("../docs/counters.js");

let serial = 0;
const cli = (args, input) =>
  execFileSync("./hll", args, { input, encoding: "utf8" });
function reject(args, input, code = 1) {
  const proc = spawnSync("./hll", args, { input, encoding: "utf8" });
  assert.equal(proc.status, code, proc.stderr);
  assert.doesNotMatch(proc.stderr, /Sanitizer|runtime error/);
}
async function check(text, field, expected, sep = 0, header = true) {
  const bytes = Buffer.from(text);
  const column = new ColumnCount(field);
  const delimiter = sep || guessSeparator(stripBOM(bytes.subarray(0, 65536)));
  await scanTable(new Blob([bytes]), delimiter, header, [column]);
  const record = "image-" + serial++;
  const args = ["count", "--column", String(field), "--compare", "-o", record];
  if (sep) args.push("--delimiter", sep === 9 ? "tab" : "comma");
  if (!header) args.push("--no-header");
  const output = cli(args, bytes);
  const reference = new Sketch();
  for (const key of expected) reference.add(Buffer.from(key));
  assert.deepEqual(reference.regs, column.sketch.regs);
  assert.deepEqual(
    fs.readFileSync(record).subarray(13, -4),
    Buffer.from(reference.regs),
  );
  if (column.exact) assert.deepEqual(column.exact, new Set(expected));
  assert.equal(column.accepted, expected.length);
  assert.ok(
    output.includes("sort -u: " + new Set(expected).size + ","),
    output,
  );
  return column;
}
async function main() {
  assert.match(cli(["--help"]), /--column/);
  reject(["count", "--column", "0"], "", 2);
  reject(["overlap", "-", "-"], "", 2);
  assert.equal(cli(["count"], "a\r\na\na\r"), "1\n");
  reject(["count", "--delimiter", "auto"], "", 2);
  const csv =
    '\ufeffid,"Last, First"\r\n1,"a,b"\r\n2,"x""y"\r\n3,"line\r\nbreak"\r\n4,\n5\n6,""\n7,"a,b"\n8,🌻';
  assert.deepEqual(previewColumns(stripBOM(Buffer.from(csv)), 44), [
    "id",
    "Last, First",
  ]);
  const csvCount = await check(csv, 2, [
    "a,b",
    'x"y',
    "line\nbreak",
    "a,b",
    "🌻",
  ]);
  assert.equal(csvCount.rows, 8);
  await check('a\tb\n1\t"hello,there"\n2\t中\n3\t\t', 2, ["hello,there", "中"]);
  await check("1,2,3\tfirst\n4,5,6\tsecond", 2, ["first", "second"], 9, false);
  await check("\ufeffa\r\na\rb\n", 1, ["a", "a", "b"], 44, false);
  await check("a,b\nx,\u0000\ny,\ufeffz", 2, ["\u0000", "\ufeffz"]);
  // Split CRLF, a UTF-8 character and escaped quotes at the slice boundary.
  for (const [tail, key] of [
    ['""x"', '"x'],
    ['🌻"', "🌻"],
    ['\r\nx"', "\nx"],
  ]) {
    const x = "a".repeat(65534);
    await check('"' + x + tail, 1, [x + key], 44, false);
  }
  const big = "b".repeat(1048577);
  const stopped = await check("key\n" + big + "\nnext", 1, [big, "next"]);
  assert.equal(stopped.exact, null);
  assert.equal(stopped.lower, 0);
  for (const bad of [
    'a,b\n1,"oops',
    'a,b\n1,"abc"x',
    'a,b\n1,a"b',
    "a\n1",
    Buffer.from([65, 44, 66, 10, 255]),
  ]) {
    reject(["count", "--column", "2"], bad);
    await assert.rejects(
      scanTable(new Blob([bad]), 44, true, [new ColumnCount(2)]),
    );
  }
  const lines = Array.from({ length: 25000 }, (_, i) => i + "," + (i + 17000));
  const data = "A,B\n" + lines.join("\n");
  const a = new ColumnCount(1),
    b = new ColumnCount(2);
  a.peer = b;
  b.peer = a;
  await scanTable(new Blob([data]), 44, true, [a, b]);
  assert.equal(a.shared + b.shared, 8000);
  const r = intersection(a.sketch, b.sketch);
  const options = ["overlap", "--column", "1", "--column-b", "2"];
  const output = cli(options, data);
  assert.match(
    output,
    new RegExp(
      "Union: " + Math.round(r.u) + "\\nIntersection: " + Math.round(r.value),
    ),
  );
  assert.ok(output.includes(r.low + " to " + r.high));
  fs.writeFileSync("both.csv", data);
  assert.equal(output, cli([...options, "-", "both.csv"], data));
  cli(["count", "--column", "1", "-o", "first"], data);
  cli(["count", "--column", "2", "-o", "second"], data);
  assert.equal(output, cli(["overlap", "--sketches", "first", "second"]));
  const many = new ColumnCount(1);
  await scanTable(
    new Blob([Array.from({ length: 100002 }, (_, i) => i + "\n").join("")]),
    44,
    false,
    [many],
  );
  assert.equal(many.exact, null);
  assert.equal(many.lower, 100000);
  assert.equal(many.accepted, 100002);
  console.log(
    "CSV, TSV, CLI, bounded exact counts, register and overlap parity passed",
  );
}
main().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
